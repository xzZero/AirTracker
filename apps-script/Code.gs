// Google services glue over Logic.gs (ingest, rollup, dashboard RPCs, setup).
// All times in sheets are numbers (ms since epoch). Blank cell = missing value.

const TABS = {
  raw: ['ts', 'node_id', 't', 'h', 'p'],
  hourly: ['hour_ts', 'node_id', 't_min', 't_avg', 't_max', 'h_min', 'h_avg', 'h_max', 'p_min', 'p_avg', 'p_max'],
  nodes: ['node_id', 'name', 'last_seen', 'sample_interval', 'upload_interval', 'fw', 'rssi', 'sensor_ok',
    'glitches', 'boot_id', 'last_seq', 't', 'h', 'p', 'ota_url', 'ota_sha256', 'ota_state'],
  config: ['key', 'value'],
};
const NC = {};
TABS.nodes.forEach(function (k, i) { NC[k] = i; });
const TEXT_COLS = { raw: [2], hourly: [2], nodes: [1, 2, 6, 15, 16, 17], config: [1, 2] }; // 1-based
const HOUR = 36e5, DAY = 864e5;

// ---------- small helpers ----------

function sh_(name) { return SpreadsheetApp.getActive().getSheetByName(name); }

function json_(o) {
  return ContentService.createTextOutput(JSON.stringify(o)).setMimeType(ContentService.MimeType.JSON);
}

// Sheet cell -> number or null ('' and junk become null).
function num_(v) {
  if (v === '' || v === null || v === undefined) return null;
  const n = Number(v);
  return isFinite(n) ? n : null;
}

function cell_(v) { return v === null ? '' : v; }

// Untrusted text for a cell: bounded, and never starts like a formula.
function text_(v, max) { return String(v == null ? '' : v).slice(0, max || 64).replace(/^[=+\-@]+/, ''); }

function config_() {
  const sh = sh_('config'), last = sh.getLastRow(), cfg = {};
  if (last >= 2) sh.getRange(2, 1, last - 1, 2).getValues().forEach(function (r) { cfg[r[0]] = r[1]; });
  return cfg;
}

function setConfig_(key, value) {
  const sh = sh_('config'), last = sh.getLastRow();
  const keys = last >= 2 ? sh.getRange(2, 1, last - 1, 1).getValues().map(function (r) { return r[0]; }) : [];
  const i = keys.indexOf(key);
  if (i >= 0) sh.getRange(i + 2, 2).setValue(value);
  else append_(sh, [[key, value]]);
}

// Appends rows with one setValues, growing the grid first (setValues past maxRows throws).
function append_(sh, rows) {
  if (!rows.length) return;
  const start = sh.getLastRow() + 1, need = start + rows.length - 1 - sh.getMaxRows();
  if (need > 0) sh.insertRowsAfter(sh.getMaxRows(), need);
  sh.getRange(start, 1, rows.length, rows[0].length).setValues(rows);
}

function tsColumn_(sh) {
  const last = sh.getLastRow();
  return last < 2 ? [] : sh.getRange(2, 1, last - 1, 1).getValues().map(function (r) { return r[0]; });
}

// Rows with fromMs <= ts <= toMs. The ts column is only nearly sorted (late samples up to
// 14 d old), so the slice is widened by maxAge on both sides and then filtered.
function readSlice_(sh, ncols, fromMs, toMs) {
  const ts = tsColumn_(sh);
  const i = lowerBound(ts, fromMs - LIMITS.maxAgeMs), j = lowerBound(ts, toMs + LIMITS.maxAgeMs + 1);
  if (i >= j) return [];
  return sh.getRange(2 + i, 1, j - i, ncols).getValues().filter(function (r) {
    return r[0] !== '' && r[0] >= fromMs && r[0] <= toMs;
  });
}

// Deletes the leading rows whose ts < cutoff; returns the count. Late rows with old ts that sit
// further down stay (reads filter by ts, so they are harmless and go with a later prune).
function deleteBefore_(sh, cutoff) {
  const ts = tsColumn_(sh);
  let n = 0;
  while (n < ts.length && (ts[n] === '' || ts[n] < cutoff)) n++;
  if (!n) return 0;
  if (n === ts.length) sh.getRange(2, 1, n, sh.getLastColumn()).clearContent(); // deleteRows cannot remove every non-frozen row
  else sh.deleteRows(2, n);
  return n;
}

function nodeRows_() {
  const sh = sh_('nodes'), last = sh.getLastRow();
  return last < 2 ? [] : sh.getRange(2, 1, last - 1, TABS.nodes.length).getValues();
}

function findNode_(rows, id) {
  for (let i = 0; i < rows.length; i++) if (String(rows[i][NC.node_id]) === String(id)) return i;
  return -1;
}

// UTC offset (ms) of the configured timezone at ms, from "+0700"-style output.
function tzOffset_(tz, ms) {
  const z = Utilities.formatDate(new Date(ms), tz, 'Z');
  const m = /^([+-])(\d\d)(\d\d)$/.exec(z);
  return m ? (m[1] === '-' ? -1 : 1) * (Number(m[2]) * HOUR + Number(m[3]) * 60000) : 0;
}

function withLock_(fn) {
  const lock = LockService.getScriptLock();
  lock.waitLock(20000); // throws on timeout: caller sees an error, nothing half-written
  try { return fn(); } finally { lock.releaseLock(); }
}

// ---------- ingest ----------

function doPost(e) {
  let body;
  try { body = JSON.parse(e.postData.contents); } catch (err) { return json_({ ok: false, error: 'bad_request' }); }
  if (!body || typeof body !== 'object') return json_({ ok: false, error: 'bad_request' });

  const cfg = config_();
  if (!cfg.token || body.token !== String(cfg.token)) return json_({ ok: false, error: 'auth' });

  const samples = body.samples == null ? [] : body.samples;
  const bootId = Number(body.boot);
  const id = text_(body.id).trim();
  if (!id || !isFinite(bootId) || !Array.isArray(samples) || !samples.every(function (s) {
    return s && typeof s === 'object' && isFinite(s.seq) && typeof s.seq === 'number' && isFinite(s.age) && typeof s.age === 'number';
  })) return json_({ ok: false, error: 'bad_request' });

  // Other errors throw on purpose: the node gets no JSON reply and keeps its buffer for a retry.
  return withLock_(function () {
    const now = Date.now();
    const rows = nodeRows_();
    const idx = findNode_(rows, id);
    const old = idx >= 0 ? rows[idx] : null;
    const prev = old && old[NC.boot_id] !== '' ? { boot_id: Number(old[NC.boot_id]), last_seq: Number(old[NC.last_seq]) } : null;

    const acc = acceptSamples(samples, prev, bootId);
    const out = [];
    let newest = null, dirty = Infinity;
    const curHour = hourStart(now);
    acc.accepted.forEach(function (s) {
      const c = cleanSample(s);
      if (!c) return;
      const ts = sampleTs(now, s.age);
      if (ts > now || now - ts > LIMITS.maxAgeMs) return; // negative age would break the near-sorted log
      out.push([ts, id, cell_(c.t), cell_(c.h), cell_(c.p)]);
      if (!newest || ts > newest.ts) newest = { ts: ts, t: c.t, h: c.h, p: c.p };
      if (ts < curHour) dirty = Math.min(dirty, hourStart(ts));
    });
    append_(sh_('raw'), out);

    if (dirty < Infinity) {
      const props = PropertiesService.getScriptProperties();
      const cur = num_(props.getProperty('dirty_from'));
      if (cur === null || dirty < cur) props.setProperty('dirty_from', String(dirty));
    }

    const row = old ? old.slice() : TABS.nodes.map(function () { return ''; });
    row[NC.node_id] = id;
    if (row[NC.name] === '') row[NC.name] = text_(body.name);
    row[NC.last_seen] = now;
    row[NC.sample_interval] = cell_(num_(body.sample_interval));
    row[NC.upload_interval] = cell_(num_(body.upload_interval));
    row[NC.fw] = text_(body.fw, 32);
    row[NC.rssi] = cell_(num_(body.rssi));
    row[NC.sensor_ok] = body.sensor === true;
    row[NC.glitches] = cell_(num_(body.glitches));
    row[NC.boot_id] = acc.boot_id;
    row[NC.last_seq] = acc.last_seq;
    if (newest) {
      row[NC.t] = cell_(newest.t); row[NC.h] = cell_(newest.h); row[NC.p] = cell_(newest.p);
    }
    const otaReport = typeof body.ota === 'string' && body.ota !== '';
    if (otaReport) row[NC.ota_state] = text_(body.ota, 48); // any result ends a pending request

    const nodes = sh_('nodes');
    if (idx >= 0) nodes.getRange(idx + 2, 1, 1, row.length).setValues([row]);
    else append_(nodes, [row]);

    const reply = { ok: true, n: out.length };
    if (!otaReport && row[NC.ota_state] === 'pending') {
      reply.ota = { url: String(row[NC.ota_url]), sha256: String(row[NC.ota_sha256]) };
    }
    return json_(reply);
  });
}

// ---------- dashboard ----------

function assertOwner_() {
  const active = Session.getActiveUser().getEmail();
  if (!active || active !== Session.getEffectiveUser().getEmail()) throw new Error('Not authorized');
}

function doGet() {
  try { assertOwner_(); } catch (err) { return HtmlService.createHtmlOutput('Not authorized'); }
  return HtmlService.createHtmlOutputFromFile('Dashboard').setTitle('AirTracker')
    .addMetaTag('viewport', 'width=device-width, initial-scale=1');
}

function getStatus() {
  assertOwner_();
  const now = Date.now();
  const recent = readSlice_(sh_('raw'), 5, now - 6 * HOUR, now);
  return {
    now: now,
    nodes: nodeRows_().map(function (r) {
      const id = String(r[NC.node_id]), t = num_(r[NC.t]), h = num_(r[NC.h]);
      const lastSeen = num_(r[NC.last_seen]), up = num_(r[NC.upload_interval]) || 300;
      const hRows = recent.filter(function (x) { return String(x[1]) === id; })
        .map(function (x) { return [x[0], num_(x[3])]; });
      return {
        id: id, name: String(r[NC.name]),
        status: lastSeen === null ? 'offline' : nodeStatus(lastSeen, up, now),
        last_seen: lastSeen, t: t, h: h, p: num_(r[NC.p]), dew: num_(dewPoint(t, h)),
        rssi: num_(r[NC.rssi]), fw: String(r[NC.fw]), glitches: num_(r[NC.glitches]),
        sensor_ok: r[NC.sensor_ok] === true, mold: moldRisk(hRows, now), upload_interval: up,
        ota_state: String(r[NC.ota_state]),
      };
    }),
  };
}

function getSeries(fromMs, toMs) {
  assertOwner_();
  fromMs = Number(fromMs); toMs = Number(toMs);
  if (!isFinite(fromMs) || !isFinite(toMs) || toMs < fromMs) throw new Error('Bad range');
  const level = levelForRange(fromMs, toMs);
  const names = {};
  nodeRows_().forEach(function (r) { names[String(r[NC.node_id])] = String(r[NC.name]); });
  const nodes = {};
  const series = function (id) {
    id = String(id);
    if (!nodes[id]) {
      nodes[id] = { name: names[id] || id, x: [], t: [], h: [], p: [], d: [] };
      if (level !== 'raw') ['tMin', 'tMax', 'hMin', 'hMax', 'pMin', 'pMax'].forEach(function (k) { nodes[id][k] = []; });
    }
    return nodes[id];
  };

  if (level === 'raw') {
    readSlice_(sh_('raw'), 5, fromMs, toMs).sort(function (a, b) { return a[0] - b[0]; }).forEach(function (r) {
      const s = series(r[1]), t = num_(r[2]), h = num_(r[3]);
      s.x.push(r[0]); s.t.push(t); s.h.push(h); s.p.push(num_(r[4])); s.d.push(num_(dewPoint(t, h)));
    });
    return { level: level, nodes: nodes };
  }

  let rows = readSlice_(sh_('hourly'), 11, fromMs, toMs).map(function (r) { return r.map(function (v, i) { return i === 1 ? String(v) : num_(v); }); });
  if (level === 'daily') {
    // shortcut: one UTC offset for the whole range, so days across a DST change shift by 1 h; fine for a chart.
    const off = tzOffset_(String(config_().timezone || Session.getScriptTimeZone()), toMs);
    const pick = function (cols) { return rows.map(function (r) { return [r[0], r[1], r[cols[0]], r[cols[1]], r[cols[2]]]; }); };
    // Daily = min of hourly mins, avg of hourly avgs, max of hourly maxes.
    const mins = aggregate(pick([2, 5, 8]), DAY, off), avgs = aggregate(pick([3, 6, 9]), DAY, off), maxs = aggregate(pick([4, 7, 10]), DAY, off);
    rows = avgs.map(function (a, i) { // same groups, same sort order in all three
      return [a[0], a[1], mins[i][2], a[3], maxs[i][4], mins[i][5], a[6], maxs[i][7], mins[i][8], a[9], maxs[i][10]];
    });
  }
  rows.forEach(function (r) {
    const s = series(r[1]);
    s.x.push(r[0]);
    s.tMin.push(r[2]); s.t.push(r[3]); s.tMax.push(r[4]);
    s.hMin.push(r[5]); s.h.push(r[6]); s.hMax.push(r[7]);
    s.pMin.push(r[8]); s.p.push(r[9]); s.pMax.push(r[10]);
    s.d.push(num_(dewPoint(r[3], r[6])));
  });
  return { level: level, nodes: nodes };
}

// ---------- admin RPCs ----------

function assertAdmin_(key) {
  assertOwner_();
  const k = String(config_().admin_key || '');
  if (!k || String(key) !== k) throw new Error('Bad admin key');
}

function updateNode_(id, fn) {
  return withLock_(function () {
    const rows = nodeRows_(), i = findNode_(rows, id);
    if (i < 0) throw new Error('Unknown node ' + id);
    const row = rows[i];
    fn(row);
    sh_('nodes').getRange(i + 2, 1, 1, row.length).setValues([row]);
    return { ok: true };
  });
}

function adminRename(key, id, name) {
  assertAdmin_(key);
  return updateNode_(id, function (row) { row[NC.name] = text_(name).trim(); });
}

function adminDeleteBefore(key, dateMs) {
  assertAdmin_(key);
  const cutoff = Number(dateMs);
  if (!isFinite(cutoff)) throw new Error('Bad date');
  return withLock_(function () {
    // shortcut: raw rows sitting below a newer row are left (rare late samples); see deleteBefore_.
    return { ok: true, rawDeleted: deleteBefore_(sh_('raw'), cutoff), hourlyDeleted: deleteBefore_(sh_('hourly'), cutoff) };
  });
}

function adminSetRetention(key, days) {
  assertAdmin_(key);
  const d = Number(days);
  if (!Number.isInteger(d) || d < 1 || d > 365) throw new Error('Retention must be 1-365 days');
  withLock_(function () { setConfig_('raw_retention_days', d); });
  return { ok: true };
}

function adminSetTimezone(key, tz) {
  assertAdmin_(key);
  tz = String(tz || '').trim();
  // formatDate silently falls back to GMT for unknown ids, so Intl does the real check.
  try { Utilities.formatDate(new Date(), tz, 'Z'); new Intl.DateTimeFormat('en-US', { timeZone: tz }); } catch (err) { throw new Error('Unknown timezone ' + tz); }
  if (!tz) throw new Error('Unknown timezone');
  withLock_(function () { setConfig_('timezone', tz); });
  return { ok: true };
}

function adminRequestOta(key, id, url, sha256) {
  assertAdmin_(key);
  url = String(url || '').trim();
  sha256 = String(sha256 || '').trim().toLowerCase();
  if (url.length > 255 || !otaValid(url, sha256)) throw new Error('Invalid OTA URL / SHA-256 (http needs a SHA-256)');
  return updateNode_(id, function (row) { row[NC.ota_url] = url; row[NC.ota_sha256] = sha256; row[NC.ota_state] = 'pending'; });
}

function adminCancelOta(key, id) {
  assertAdmin_(key);
  return updateNode_(id, function (row) { row[NC.ota_url] = ''; row[NC.ota_sha256] = ''; row[NC.ota_state] = ''; });
}

// ---------- triggers ----------

// Recomputes hourly rows from min(dirty_from, last hourly + 1 h) up to the last completed hour.
function rollupHourly() {
  withLock_(function () {
    const now = Date.now(), curHour = hourStart(now);
    const props = PropertiesService.getScriptProperties();
    const hourly = sh_('hourly'), hts = tsColumn_(hourly);
    const lastH = hts.length ? num_(hts[hts.length - 1]) : null;
    let from = lastH === null ? 0 : lastH + HOUR;
    const dirty = num_(props.getProperty('dirty_from'));
    if (dirty !== null) from = Math.min(from, dirty);
    // Never recompute hours that pruneRaw may already have cut into (would shrink hourly).
    const days = num_(config_().raw_retention_days) || 30;
    from = Math.max(from, hourStart(now - days * DAY) + HOUR);
    if (from < curHour) {
      const rows = readSlice_(sh_('raw'), 5, from, curHour - 1)
        .map(function (r) { return [r[0], String(r[1]), num_(r[2]), num_(r[3]), num_(r[4])]; });
      const agg = aggregate(rows, HOUR, 0).map(function (a) { return a.map(cell_); });
      const i = lowerBound(hts, from); // hourly is kept sorted: its tail >= from is replaced
      if (i < hts.length) hourly.getRange(2 + i, 1, hts.length - i, TABS.hourly.length).clearContent();
      append_(hourly, agg);
    }
    props.deleteProperty('dirty_from');
  });
}

function pruneRaw() {
  withLock_(function () {
    const days = num_(config_().raw_retention_days) || 30;
    deleteBefore_(sh_('raw'), Date.now() - days * DAY);
  });
}

// ---------- one-time setup (run from the editor) ----------

function setup() {
  const ss = SpreadsheetApp.getActive();
  Object.keys(TABS).forEach(function (name) {
    const cols = TABS[name];
    const sh = ss.getSheetByName(name) || ss.insertSheet(name);
    sh.getRange(1, 1, 1, cols.length).setValues([cols]);
    // Unused columns count against the spreadsheet cell cap.
    if (sh.getMaxColumns() > cols.length) sh.deleteColumns(cols.length + 1, sh.getMaxColumns() - cols.length);
    // Text columns stay text: ids like "001234", fw "1.10", tokens like "12e34..." would turn into numbers.
    TEXT_COLS[name].forEach(function (c) { sh.getRange(1, c, sh.getMaxRows(), 1).setNumberFormat('@'); });
  });

  const cfg = config_();
  const uuid = function () { return Utilities.getUuid().replace(/-/g, ''); };
  if (!cfg.token) setConfig_('token', uuid());
  if (!cfg.admin_key) setConfig_('admin_key', uuid());
  if (!cfg.raw_retention_days) setConfig_('raw_retention_days', 30);
  if (!cfg.timezone) setConfig_('timezone', Session.getScriptTimeZone());

  ScriptApp.getProjectTriggers().forEach(function (t) {
    if (['rollupHourly', 'pruneRaw'].indexOf(t.getHandlerFunction()) >= 0) ScriptApp.deleteTrigger(t);
  });
  ScriptApp.newTrigger('rollupHourly').timeBased().everyHours(1).create();
  ScriptApp.newTrigger('pruneRaw').timeBased().everyDays(1).atHour(3).create();

  const now = config_();
  console.log('token: ' + now.token);
  console.log('admin_key: ' + now.admin_key);
  console.log('timezone: ' + now.timezone + ', raw_retention_days: ' + now.raw_retention_days);
}
