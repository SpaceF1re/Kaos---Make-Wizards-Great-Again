// SPDX-License-Identifier: MPL-2.0
// What docs/play's SEND TO THE FM-1 sends, to a file for the virtual FM-1:  node unit/usb_page.js SOUND.wav FRAMES.bin
// (needs Playwright). The page meets a MIDI port that keeps each frame and answers as the firmware in the page does.
// Then:  FRAMES=FRAMES.bin build/unit/uitest
const { chromium } = require('playwright'), fs = require('fs'), path = require('path');
(async () => {
  const b = await chromium.launch(), p = await b.newPage();
  await p.addInitScript(() => {
    window._sent = []; let hear = null;
    const inp = { name: 'KAOS LOOPS', addEventListener: (t, f) => { hear = f; }, removeEventListener: () => { hear = null; } };
    const out = { name: 'KAOS LOOPS', send: d => {
      const q = [...d]; window._sent.push(q);
      const at = _x.sxin(); new Uint8Array(_x.memory.buffer, at, q.length - 2).set(q.slice(1, -1)); _x.sysex(q.length - 2);
      const a = new Uint8Array(_x.memory.buffer, _x.sxout(), 128).slice(), n = a.indexOf(0xF7) + 1;
      setTimeout(() => hear && hear({ data: a.slice(0, n) }), 0);
    } };
    navigator.requestMIDIAccess = async () => ({ inputs: new Map([['i', inp]]), outputs: new Map([['o', out]]) });
  });
  await p.goto('file://' + path.resolve(__dirname, '../docs/play/index.html')); await p.waitForFunction('window._frames');
  await p.setInputFiles('#file', process.argv[2]); await p.waitForFunction('!document.getElementById("usb").disabled');
  await p.click('#usb'); await p.waitForFunction('/^(Sent|The FM-1 did|The browser did)/.test(document.getElementById("st").textContent)', null, { timeout: 60000 });
  const f = await p.evaluate('_sent'); console.log(await p.textContent('#st'), f.length + ' frames, the longest ' + Math.max(...f.map(x => x.length)) + ' bytes');
  fs.writeFileSync(process.argv[3], Buffer.concat(f.map(x => Buffer.from([x.length & 255, x.length >> 8, ...x])))); await b.close();
})();
