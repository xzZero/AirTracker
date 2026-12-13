// Pure logic, no Google services. Plain globals: Apps Script runs all .gs files in one scope.
var LIMITS = { tMin: -40, tMax: 85, hMin: 0, hMax: 100, pMin: 300, pMax: 1100, maxAgeMs: 14 * 864e5 };

function _inRange(v, lo, hi) {
  return typeof v === 'number' && isFinite(v) && v >= lo && v <= hi ? v : null;
}

// Out-of-range channels become null; null if no channel survives.
function cleanSample(s) {
  var t = _inRange(s.t, LIMITS.tMin, LIMITS.tMax);
  var h = _inRange(s.h, LIMITS.hMin, LIMITS.hMax);
  var p = _inRange(s.p, LIMITS.pMin, LIMITS.pMax);
  if (t === null && h === null && p === null) return null;
  var out = {};
  for (var k in s) out[k] = s[k];
  out.t = t; out.h = h; out.p = p;
  return out;
}

function acceptSamples(samples, node, bootId) {
  var sameBoot = node && node.boot_id === bootId;
  var last = sameBoot ? node.last_seq : -1;
  var accepted = samples.filter(function (s) { return !sameBoot || s.seq > node.last_seq; })
    .sort(function (a, b) { return a.seq - b.seq; });
  for (var i = 0; i < accepted.length; i++) if (accepted[i].seq > last) last = accepted[i].seq;
  return { accepted: accepted, boot_id: bootId, last_seq: last };
}

function sampleTs(nowMs, ageS) { return nowMs - ageS * 1000; }

function levelForRange(fromMs, toMs) {
  var span = toMs - fromMs;
  if (span <= 7 * 864e5) return 'raw';
  if (span <= 366 * 864e5) return 'hourly';
  return 'daily';
}

// First index i with sortedArr[i] >= x.
function lowerBound(sortedArr, x) {
  var lo = 0, hi = sortedArr.length;
  while (lo < hi) {
    var mid = (lo + hi) >> 1;
    if (sortedArr[mid] < x) lo = mid + 1; else hi = mid;
  }
  return lo;
}

function _stats(vals) {
  var v = vals.filter(function (x) { return x !== null && x !== undefined; });
  if (!v.length) return [null, null, null];
  var sum = 0, mn = v[0], mx = v[0];
  for (var i = 0; i < v.length; i++) { sum += v[i]; if (v[i] < mn) mn = v[i]; if (v[i] > mx) mx = v[i]; }
  return [mn, Math.round(sum / v.length * 100) / 100, mx];
}

function aggregate(rows, bucketMs, tzOffsetMs) {
  var groups = {};
  rows.forEach(function (r) {
    var b = Math.floor((r[0] + tzOffsetMs) / bucketMs) * bucketMs - tzOffsetMs;
    var key = b + '|' + r[1];
    (groups[key] = groups[key] || { b: b, n: r[1], rows: [] }).rows.push(r);
  });
  return Object.keys(groups).map(function (k) { return groups[k]; })
    .sort(function (a, b) { return a.b - b.b || (a.n < b.n ? -1 : a.n > b.n ? 1 : 0); })
    .map(function (g) {
      var col = function (i) { return _stats(g.rows.map(function (r) { return r[i]; })); };
      return [g.b, g.n].concat(col(2), col(3), col(4));
    });
}

function hourStart(ms) { return Math.floor(ms / 36e5) * 36e5; }

function nodeStatus(lastSeenMs, uploadS, nowMs) {
  var age = nowMs - lastSeenMs, per = uploadS * 1000;
  if (age > 3 * per) return 'offline';
  if (age > 1.5 * per) return 'late';
  return 'ok';
}

function dewPoint(t, h) {
  if (t === null || h === null || t === undefined || h === undefined) return null;
  var g = Math.log(h / 100) + 17.62 * t / (243.12 + t);
  return 243.12 * g / (17.62 - g);
}

function moldRisk(rows, nowMs) {
  var recent = rows.filter(function (r) { return r[0] >= nowMs - 6 * 36e5 && r[1] !== null; });
  if (!recent.length) return false;
  var oldest = Math.min.apply(null, recent.map(function (r) { return r[0]; }));
  return oldest <= nowMs - 5.5 * 36e5 && recent.every(function (r) { return r[1] > 65; });
}

function otaValid(url, sha256) {
  var https = /^https:\/\//.test(url), http = /^http:\/\//.test(url);
  if (!https && !http) return false;
  if (sha256 !== undefined && sha256 !== null && sha256 !== '') return /^[0-9a-fA-F]{64}$/.test(sha256);
  return https;
}
