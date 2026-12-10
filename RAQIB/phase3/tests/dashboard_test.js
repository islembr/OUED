const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const assert = require('node:assert/strict');

const source = fs.readFileSync(path.join(__dirname, '../../03_PC_Dashboard/dashboard.py'), 'utf8');
const script = source.split('<script>')[1].split('</script>')[0]
  .replace('setInterval(refresh, 700); refresh();', '');
const elements = {};
let response;
const ctx = vm.createContext({
  document: {getElementById(id) {
    return elements[id] ??= {getContext() { return {clearRect() {}}; }};
  }},
  fetch: async () => ({json: async () => response}),
});
vm.runInContext(script, ctx);

(async () => {
  response = {serial_connected: true, last_seen_age_s: 0.2, history: [],
              stats: {mic_valid: 1, mic_db: -120, mic_peak: 0}};
  await ctx.refresh();
  assert.equal(elements.micdb.textContent, -120);
  response.stats = {mic_valid: 0, mic_db: 0, mic_peak: 0};
  await ctx.refresh();
  assert.equal(elements.micdb.textContent, '-');
  response.stats = {mic_valid: 1, mic_db: -14.1, mic_peak: 20};
  response.last_seen_age_s = 3;
  await ctx.refresh();
  assert.equal(elements.micdb.textContent, '-');
  console.log('PASS: acoustic display distinguishes valid low audio from invalid or stale telemetry');
})().catch(error => { console.error(error); process.exitCode = 1; });
