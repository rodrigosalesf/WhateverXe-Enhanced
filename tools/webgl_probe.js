// Public Canvas and WebGL checks for a generated 8-by-8 image.
(() => {
    const size = 8;
    const expected = [[255, 0, 0, 255], [0, 0, 255, 255]];
    // Read the opposite end of each horizontal stripe. WebGL's origin is lower left.
    const coordinates = [[0, 0], [size - 1, size - 1]];
    const matches = (pixels) => pixels.every((pixel, i) =>
        pixel.every((value, channel) => value === expected[i][channel]));
    function canvas() {
        const element = document.createElement("canvas");
        element.width = element.height = size;
        return element;
    }

    function canvas2d() {
        try {
            const context = canvas().getContext("2d");
            if (!context) return {status: "context-unavailable"};
            context.fillStyle = "#ff0000";
            context.fillRect(0, 0, size, size);
            context.fillStyle = "#0000ff";
            context.fillRect(0, size / 2, size, size / 2);
            const pixels = coordinates.map(([x, y]) => Array.from(context.getImageData(x, y, 1, 1).data));
            return {status: matches(pixels) ? "pass" : "pixel-mismatch", pixels};
        } catch (error) {
            return {status: "exception", error: error.name};
        }
    }

    function webgl(name) {
        let stage = "context";
        try {
            const gl = canvas().getContext(name, {preserveDrawingBuffer: true, antialias: false});
            if (!gl) return {status: "context-unavailable"};
            function check() {
                const error = gl.getError();
                if (error === gl.CONTEXT_LOST_WEBGL || gl.isContextLost()) {
                    return {status: "context-lost", stage, error};
                }
                if (error !== gl.NO_ERROR) return {status: "gl-error", stage, error};
                return null;
            }
            let failure = check();
            if (failure) return failure;
            stage = "clear";
            if (gl.drawingBufferWidth !== size || gl.drawingBufferHeight !== size) {
                return {status: "unexpected-drawing-buffer", stage,
                    width: gl.drawingBufferWidth, height: gl.drawingBufferHeight};
            }
            gl.clearColor(1, 0, 0, 1);
            gl.clear(gl.COLOR_BUFFER_BIT);
            gl.enable(gl.SCISSOR_TEST);
            gl.scissor(0, size / 2, size, size / 2);
            gl.clearColor(0, 0, 1, 1);
            gl.clear(gl.COLOR_BUFFER_BIT);
            failure = check();
            if (failure) return failure;
            stage = "read-pixels";
            const pixels = [];
            for (const [x, y] of coordinates) {
                const pixel = new Uint8Array(4).fill(0x7b);
                gl.readPixels(x, y, 1, 1, gl.RGBA, gl.UNSIGNED_BYTE, pixel);
                failure = check();
                if (failure) return failure;
                pixels.push(Array.from(pixel));
            }
            return {status: matches(pixels) ? "pass" : "pixel-mismatch", pixels};
        } catch (error) {
            return {status: "exception", stage, error: error.name};
        }
    }

    return {canvas2d: canvas2d(), webgl1: webgl("webgl"), webgl2: webgl("webgl2")};
})()
