// Execute the actual embedded dashboard script with a minimal DOM and API stub.
const fs = require('fs');
const path = require('path');
const vm = require('vm');
const assert = require('assert');
const source = fs.readFileSync(path.join(__dirname, '../../03_PC_Dashboard/dashboard.py'), 'utf8');
const script = source.split('<script>')[1].split('</script>')[0]
  .replace('setInterval(refresh, 700); refresh();', '');
const elements = {};
const element = id => elements[id] ||= {
  textContent: '', className: '', innerHTML: '', width: 800, height: 180,
  getContext: () => ({clearRect() {}})
};
let payload;
const context = vm.createContext({
  document: {getElementById: element},
  fetch: async () => ({json: async () => payload})
});
vm.runInContext(script, context);
(async () => {
  const names = ['DISABLED', 'NO ECHO', 'VALID EMPTY', 'VALID WATER',
    'UNCALIBRATED', 'OUT OF RANGE', 'INSUFFICIENT / UNRELIABLE'];
  for (let status = 0; status <= 6; status++) {
    const valid = status === 2 || status === 3;
    payload = {serial_connected: true, last_seen_age_s: 0.2, stats: {
      us_status: status, us_valid: +valid, us_depth_cm: valid ? (status === 2 ? 0 : 20) : null,
      us_dist_cm: status === 1 ? null : 100, us_echo_us: status === 1 ? 0 : 5820
    }};
    await context.refresh();
    assert.strictEqual(element('usstatus').textContent, names[status]);
    assert.strictEqual(element('depth').textContent, valid ? (status === 2 ? '0.0' : '20.0') : '-');
    assert.strictEqual(element('dist').textContent, status === 1 ? '-' : '100.0');
  }
  payload.stats = {us_status: 2, us_valid: 1, us_depth_cm: 0};
  payload.last_seen_age_s = 3;
  await context.refresh();
  assert.strictEqual(element('depth').textContent, '-');
  assert.strictEqual(element('usstatus').textContent, 'STALE / NO TELEMETRY');
  console.log('PASS: actual dashboard script renders all statuses, valid zero, raw diagnostics and stale data');
})().catch(e => { console.error(e); process.exitCode = 1; });
