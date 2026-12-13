import test from 'node:test';
import assert from 'node:assert/strict';
import { load } from './load.mjs';

const L = load();
const plain = (x) => JSON.parse(JSON.stringify(x)); // vm objects have a foreign prototype

test('cleanSample', () => {
  assert.equal(plain(L.cleanSample({ t: 90, h: 50, p: 1000 })).t, null);
  assert.equal(plain(L.cleanSample({ t: 90, h: 50, p: 1000 })).h, 50);
  assert.equal(L.cleanSample({ t: 90, h: 101, p: 5 }), null);
});

test('acceptSamples dedupes by seq', () => {
  const r = plain(L.acceptSamples([{ seq: 9 }, { seq: 10 }, { seq: 11 }], { boot_id: 7, last_seq: 10 }, 7));
  assert.deepEqual(r.accepted.map((s) => s.seq), [11]);
  assert.equal(r.last_seq, 11);
});

test('acceptSamples resets on new boot id', () => {
  const r = plain(L.acceptSamples([{ seq: 1 }, { seq: 0 }], { boot_id: 7, last_seq: 500 }, 8));
  assert.deepEqual(r.accepted.map((s) => s.seq), [0, 1]);
  assert.equal(r.boot_id, 8);
});

test('acceptSamples heartbeat', () => {
  const r = plain(L.acceptSamples([], null, 5));
  assert.deepEqual(r, { accepted: [], boot_id: 5, last_seq: -1 });
  assert.equal(L.acceptSamples([], { boot_id: 5, last_seq: 9 }, 5).last_seq, 9);
});

test('levelForRange', () => {
  const d = 864e5;
  assert.equal(L.levelForRange(0, d), 'raw');
  assert.equal(L.levelForRange(0, 7 * d), 'raw');
  assert.equal(L.levelForRange(0, 30 * d), 'hourly');
  assert.equal(L.levelForRange(0, 366 * d), 'hourly');
  assert.equal(L.levelForRange(0, 730 * d), 'daily');
});

test('lowerBound', () => {
  assert.equal(L.lowerBound([1, 3, 3, 5], 3), 1);
  assert.equal(L.lowerBound([1, 3, 3, 5], 6), 4);
});

test('aggregate', () => {
  const out = plain(L.aggregate([[1000, 'a', 20, null, 1000], [2000, 'a', 22, null, 1010], [3000, 'a', null, 50, 1000]], 36e5, 0));
  assert.deepEqual(out, [[0, 'a', 20, 21, 22, 50, 50, 50, 1000, 1003.33, 1010]]);
  assert.deepEqual(plain(L.aggregate([[1000, 'a', null, null, null]], 36e5, 0)), [[0, 'a', null, null, null, null, null, null, null, null, null]]);
  // tz offset shifts day boundaries
  const h = 36e5;
  const days = plain(L.aggregate([[21 * h, 'a', 1, 1, 1000], [25 * h, 'b', 1, 1, 1000]], 24 * h, 2 * h));
  assert.deepEqual(days.map((r) => [r[0], r[1]]), [[-2 * h, 'a'], [22 * h, 'b']]);
});

test('nodeStatus', () => {
  assert.equal(L.nodeStatus(0, 300, 400e3), 'ok');
  assert.equal(L.nodeStatus(0, 300, 500e3), 'late');
  assert.equal(L.nodeStatus(0, 300, 901e3), 'offline');
});

test('dewPoint', () => {
  assert.ok(Math.abs(L.dewPoint(25, 50) - 13.85) < 0.1);
  assert.equal(L.dewPoint(null, 50), null);
});

test('moldRisk', () => {
  const now = 10 * 36e5, h = 36e5;
  const mk = (extra) => [[now - 6.5 * h, 70], [now - 5.9 * h, 70], [now - 3 * h, 70], [now - 0.1 * h, 70]].concat(extra);
  assert.equal(L.moldRisk(mk([]), now), true);
  assert.equal(L.moldRisk(mk([[now - h, 60]]), now), false);
  assert.equal(L.moldRisk([[now - h, 70]], now), false);
});

test('otaValid', () => {
  const sha = 'A'.repeat(64);
  assert.equal(L.otaValid('http://x/f.bin'), false);
  assert.equal(L.otaValid('http://x/f.bin', sha), true);
  assert.equal(L.otaValid('https://x/f.bin'), true);
  assert.equal(L.otaValid('https://x/f.bin', 'abc'), false);
  assert.equal(L.otaValid('ftp://x/f.bin', sha), false);
});
