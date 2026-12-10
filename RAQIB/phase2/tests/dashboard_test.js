const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const assert = require('node:assert/strict');

const app = fs.readFileSync(path.join(__dirname, '../../03_PC_Dashboard/dashboard.py'), 'utf-8');
const script = app.split('<script>')[1].split('</script>')[0];
const elements = {};
let response;
const context = vm.createContext({
  document: {getElementById(id) {
    return elements[id] ??= {getContext() {return {clearRect() {}};}};
  }},
  fetch: async () => ({json: async () => response}),
});
vm.runInContext(script.replace('setInterval(refresh, 700); refresh();', ''), context);

(async () => {
  response = {serial_connected: true, last_seen_age_s: 0.2,
              stats: {rain_valid: 1, rain_pct: 0, soil_valid: 0, soil_pct: 0}, history: []};
  await context.refresh();
  assert.equal(elements.rainpct.textContent, 0);
  assert.equal(elements.rainstatus.textContent, 'Valid');
  assert.equal(elements.soilpct.textContent, '-');
  assert.equal(elements.soilstatus.textContent, 'Unavailable');
  response.last_seen_age_s = 3;
  await context.refresh();
  assert.equal(elements.rainpct.textContent, '-');
  assert.equal(elements.rainstatus.textContent, 'No current telemetry');
  console.log('PASS: analog dashboard preserves valid zero and hides fault and stale percentages');
})().catch(err => { console.error(err); process.exitCode = 1; });
