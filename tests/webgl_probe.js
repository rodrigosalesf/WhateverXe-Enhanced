"use strict";

const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");

const script = fs.readFileSync(path.join(__dirname, "../tools/webgl_probe.js"), "utf8");
const red = [255, 0, 0, 255];
const blue = [0, 0, 255, 255];
function observe(webgl2, canvas2d = null) {
    const document = {
        createElement: () => ({
            getContext: (name) => ({webgl: null, webgl2, "2d": canvas2d})[name]
        })
    };
    return JSON.parse(JSON.stringify(vm.runInNewContext(script, {document})));
}

function context({error = 0, lost = false, failAt = 0, pixels = [red, blue]} = {}) {
    let calls = 0;
    let reads = 0;
    return {
        CONTEXT_LOST_WEBGL: 37442, NO_ERROR: 0,
        drawingBufferWidth: 8, drawingBufferHeight: 8,
        getError: () => ++calls === failAt ? error : 0,
        isContextLost: () => lost,
        clearColor() {}, clear() {}, enable() {}, scissor() {},
        readPixels(x, y, width, height, format, type, buffer) {
            assert.deepEqual([x, y, width, height], reads === 0 ? [0, 0, 1, 1] : [7, 7, 1, 1]);
            buffer.set(pixels[reads++]);
        }
    };
}

assert.deepEqual(observe(null), {
    canvas2d: {status: "context-unavailable"},
    webgl1: {status: "context-unavailable"}, webgl2: {status: "context-unavailable"}
});
assert.deepEqual(observe(context()).webgl2, {status: "pass", pixels: [red, blue]});
assert.deepEqual(observe(context({pixels: [red, red]})).webgl2,
    {status: "pixel-mismatch", pixels: [red, red]});
assert.deepEqual(observe(context({error: 37442, failAt: 3})).webgl2,
    {status: "context-lost", stage: "read-pixels", error: 37442});
assert.deepEqual(observe(context({lost: true})).webgl2,
    {status: "context-lost", stage: "context", error: 0});
assert.deepEqual(observe(context({error: 1282, failAt: 2})).webgl2,
    {status: "gl-error", stage: "clear", error: 1282});
const broken = context();
broken.readPixels = () => { throw new TypeError(); };
assert.deepEqual(observe(broken).webgl2,
    {status: "exception", stage: "read-pixels", error: "TypeError"});
const canvas2d = {
    fillRect() {},
    getImageData: (x, y) => ({data: y === 0 ? red : blue})
};
assert.deepEqual(observe(null, canvas2d).canvas2d, {status: "pass", pixels: [red, blue]});
canvas2d.getImageData = () => { throw new TypeError(); };
assert.deepEqual(observe(context(), canvas2d).canvas2d,
    {status: "exception", error: "TypeError"});
assert.equal(observe(context(), canvas2d).webgl2.status, "pass");
console.log("PASS Canvas/WebGL probe classifications and readback coordinates");
