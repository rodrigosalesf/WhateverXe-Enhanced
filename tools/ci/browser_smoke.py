#!/usr/bin/env python3
"""Deterministic browser smoke test; not a GPU benchmark."""
import argparse
import json

from playwright.sync_api import sync_playwright

HTML = """<!doctype html><meta charset="utf-8">
<title>WhateverXe browser qualification</title>
<style>body{margin:0;height:2400px}#tile{width:64px;height:64px;background:#246}</style>
<canvas id="canvas" width="32" height="16"></canvas><div id="tile"></div>
<script>
const ctx = document.querySelector('#canvas').getContext('2d');
ctx.fillStyle = '#ff0000'; ctx.fillRect(0,0,16,16);
ctx.fillStyle = '#0000ff'; ctx.fillRect(16,0,16,16);
window.framesSeen = 0;
function tick() {
  window.framesSeen++;
  document.querySelector('#tile').style.transform = `translateX(${window.framesSeen}px)`;
  if (window.framesSeen < 8) requestAnimationFrame(tick);
}
requestAnimationFrame(tick);
</script>"""


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--browser', choices=('chromium', 'firefox', 'webkit'), required=True)
    parser.add_argument('--headed', action='store_true')
    parser.add_argument('--executable-path', help='Explicit local browser override; record provenance')
    args = parser.parse_args()
    with sync_playwright() as pw:
        engine = getattr(pw, args.browser)
        options = {'headless': not args.headed, 'timeout': 30000}
        if args.executable_path:
            options['executable_path'] = args.executable_path
        browser = engine.launch(**options)
        try:
            page = browser.new_page(viewport={'width': 800, 'height': 600})
            page.set_default_timeout(10000)
            page.route('**/*', lambda route: route.abort())
            errors = []
            page.on('pageerror', lambda error: errors.append(str(error)))
            page.set_content(HTML, wait_until='load')
            page.wait_for_function('window.framesSeen === 8')
            pixels = page.locator('#canvas').evaluate('''c => {
                const ctx = c.getContext('2d');
                return [Array.from(ctx.getImageData(4,4,1,1).data),
                        Array.from(ctx.getImageData(20,4,1,1).data)];
            }''')
            require(pixels == [[255, 0, 0, 255], [0, 0, 255, 255]], 'Canvas pixel mismatch')
            require(page.locator('#tile').evaluate('e => e.getBoundingClientRect().left') == 8,
                    'Animation transform mismatch')
            page.evaluate('window.scrollTo(0, 900)')
            page.wait_for_function('window.scrollY === 900')
            require(not errors, f'Page errors: {errors}')
            print(json.dumps({'status': 'pass', 'browser': args.browser,
                              'browser_version': browser.version, 'headed': args.headed,
                              'executable_override': bool(args.executable_path),
                              'canvas': True, 'animation': True, 'scroll': True,
                              'gpu_performance_verified': False}, sort_keys=True))
        finally:
            browser.close()


if __name__ == '__main__':
    main()
