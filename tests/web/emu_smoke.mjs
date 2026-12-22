// SPDX-License-Identifier: MPL-2.0
// 브라우저 에뮬레이터(app.wasm)가 실제로 도는지 화면·소리로 확인한다. 브라우저 없이 Node 로 돌린다.
//   node tests/web/emu_smoke.mjs [app/build/site/emu/app.wasm]
// 언어마다: 켜기 -> 언어 선택 -> 메뉴 -> 자유 연주(건반 소리) -> 그루브박스(재생 소리). 저장한 언어가 다시 켜도 남는지도 본다.
import { readFileSync } from "node:fs";

const file = process.argv[2] || "app/build/site/emu/app.wasm";
const wasm = await WebAssembly.compile(readFileSync(file));
const BTN = { SEL: 1, HOME: 6, PLAY: 10 };                 // base/web/emu/index.html 의 버튼 번호
const RATE = 44100, BLOCK = 128;
let failed = 0, passed = 0;
function check(name, ok, detail = "") {
  if (ok) passed++; else failed++;
  console.log(`${ok ? "  ok  " : "FAIL  "}${name}${detail ? ` (${detail})` : ""}`);
}

async function boot(store = {}) {
  let ns = 0n, mem;
  const wasi = new Proxy({
    clock_time_get: (id, prec, out) => { new DataView(mem.buffer).setBigUint64(out, ns, true); return 0; },
    fd_write: (fd, iov, n, out) => { new DataView(mem.buffer).setUint32(out, 0, true); return 0; },
  }, { get: (t, k) => t[k] || (() => 0) });
  const { exports: ex } = await WebAssembly.instantiate(wasm, {
    wasi_snapshot_preview1: wasi, env: new Proxy({}, { get: () => () => 0 }),
  });
  mem = ex.memory;
  ex._initialize?.();
  for (const [o, b] of Object.entries(store)) {
    new Uint8Array(mem.buffer, ex.web_store(+o), b.length).set(b);
    ex.web_store_set_len(+o, b.length);
  }
  ex.web_master(2800);
  ex.web_boot();
  const dev = {
    run(ms) {                                              // ms 만큼 돌리고 소리의 RMS 를 돌려준다
      let sum = 0, n = 0, bad = 0;
      for (let f = 0; f < ms * RATE / 1000; f += BLOCK) {
        ns += BigInt(Math.round(BLOCK * 1e9 / RATE));
        ex.web_render(BLOCK);
        for (const v of new Float32Array(mem.buffer, ex.web_out_l(), BLOCK)) {
          if (!Number.isFinite(v) || Math.abs(v) > 1) bad++;
          sum += v * v; n++;
        }
      }
      return { rms: Math.sqrt(sum / n), bad };
    },
    tap(b) { ex.web_buttons(1 << BTN[b]); dev.run(60); ex.web_buttons(0); dev.run(200); },
    select(n) { ex.web_enc(0, n); dev.run(100); },
    keys(mask) { ex.web_keys(mask); },
    screen() { return new Uint16Array(mem.buffer, ex.web_fb(), 240 * 240).slice(); },
    store() {
      const s = {};
      for (let o = 0; o < ex.web_nobj(); o++) {
        const n = ex.web_store_len(o);
        if (n >= 0) s[o] = new Uint8Array(mem.buffer, ex.web_store(o), n).slice();
      }
      return s;
    },
  };
  dev.run(800);
  return dev;
}
const differ = (a, b) => a.reduce((n, v, i) => n + (v !== b[i]), 0);

const menus = [];
for (const [lang, steps] of [["ko", 0], ["en", 1], ["ja", 2]]) {
  const d = await boot();
  const first = d.screen();
  check(`${lang}: 켜면 화면이 그려진다`, new Set(first).size > 3, `색 ${new Set(first).size}가지`);
  if (steps) d.select(steps);
  d.tap("SEL");
  const menu = d.screen();
  menus.push(menu);
  check(`${lang}: SEL 로 메뉴가 열린다`, differ(first, menu) > 500, `바뀐 점 ${differ(first, menu)}`);

  d.select(1); d.tap("SEL");
  check(`${lang}: 자유 연주가 열린다`, differ(menu, d.screen()) > 500);
  const quiet = d.run(300).rms;
  d.keys(1 << 12);
  const note = d.run(500);
  d.keys(0); d.run(1500);
  check(`${lang}: 건반을 누르면 소리가 난다`, note.rms > 0.005 && note.rms > quiet * 10 && !note.bad, `RMS ${quiet.toFixed(4)} -> ${note.rms.toFixed(4)}`);

  d.tap("HOME"); d.select(1); d.tap("SEL");
  const before = d.screen();
  d.tap("PLAY");
  const beat = d.run(2000);
  check(`${lang}: 그루브박스를 재생하면 소리가 나고 화면이 움직인다`, beat.rms > 0.005 && !beat.bad && differ(before, d.screen()) > 20, `RMS ${beat.rms.toFixed(4)}`);
  d.tap("PLAY");
  d.tap("HOME"); d.run(4000);
  const again = await boot(d.store());
  check(`${lang}: 다시 켜도 고른 언어로 메뉴가 나온다`, differ(first, again.screen()) > 500);
}
check("세 언어의 메뉴 화면이 서로 다르다", differ(menus[0], menus[1]) > 200 && differ(menus[1], menus[2]) > 200 && differ(menus[0], menus[2]) > 200);
console.log(`에뮬레이터 확인: 통과 ${passed}, 실패 ${failed}`);
process.exit(failed ? 1 : 0);
