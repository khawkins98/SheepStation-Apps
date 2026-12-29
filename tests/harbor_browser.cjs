// Exercise the WebAssembly delivered inside the offline HTML, including
// the chart buffer shared with the browser. No DOM or browser dependencies.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const html = fs.readFileSync('out/harbor-watch/HarborWatch.html', 'utf8');
const encoded = html.match(/atob\("([A-Za-z0-9+/=]+)"\)/);
assert.ok(encoded, 'missing embedded game');
const bytes = Buffer.from(encoded[1], 'base64');
assert.deepEqual(bytes, fs.readFileSync('build/harbor-watch/watch.wasm'));

let pixels;
const game = new WebAssembly.Instance(new WebAssembly.Module(bytes), {env: {
    fill() {},
    say() {},
    blitChartBuf(x, y, w, h) {
        assert.deepEqual([x, y, w, h], [12, 46, 432, 312]);
        const ptr = game.chartPixels();
        pixels ??= new Uint8ClampedArray(game.memory.buffer, ptr, w*h*4);
        assert.equal(pixels.byteOffset, ptr);
        assert.equal(pixels.buffer, game.memory.buffer);
    }
}}).exports;

game.initGame(1);
game.render();
const initial = pixels.slice();
assert.ok(initial.some(c => c !== 0));
game.tap(216, 130);
game.tap(288, 274);
game.stepEffect(60);
game.render();
assert.equal(game.readyToLaunch(), 1);
assert.ok(pixels.some((c, i) => c !== initial[i]), 'stale chart after repairs');
game.keyGame(13, 1);
game.keyGame(32, 1);
assert.ok(game.render(), 'missing cannon animation');
game.stepEffect(60);
game.keyGame(13, 1);
assert.ok(game.render(), 'missing enemy volley');
game.stepEffect(120);
assert.equal(game.render(), 0);
console.log('Harbor Watch embedded game, repairs, cannon and volley passed');
