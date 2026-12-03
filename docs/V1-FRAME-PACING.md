# v1.0.11 — frame pacing and presentation latency

First increment: repeated reference measurements. Base: 17bcbc7b9ac2e3216a18f1f196197ee8a2b879ec; physically tested #470 source 03e5e3160b04aaf883d904b83e6f7cc9837df487, RELEASE UUID DC2402C9-EEDF-3880-AABF-0B9EA29E19B8. No kernel or EFI changes.

The existing windowed-clear-v1 analyzer accepts three to ten matched captures, rejects duplicate declared starts, incomplete presentations, mismatched display/GPU identity, refresh and queue cap, and reports min/median/max across independent run statistics (not pooled percentiles). Partial timing metrics remain null. JSON reads are byte-bounded and duplicate keys rejected.

After the macOS diagnostic build passes, capture three separate runs from the graphical desktop, with unchanged setup. From the checkout, using the compiled Swift diagnostic:

```sh
mkdir -p "$HOME/Desktop/WEX-frame-baseline"
for i in 1 2 3; do
    ./build/diagnostics/e6_ui_probe --run > "$HOME/Desktop/WEX-frame-baseline/run-$i.json" || exit 1
    sleep 3
done
python3 tools/e6_ui_probe.py "$HOME/Desktop/WEX-frame-baseline/run-1.json" \
    --repeat "$HOME/Desktop/WEX-frame-baseline/run-2.json" \
    --repeat "$HOME/Desktop/WEX-frame-baseline/run-3.json"
```

Match hardware, loaded kext UUID, macOS, Graphics package, display mode/ICC, brightness, power, workload and thermal conditions externally. Distinct declared starts are not authenticated evidence. The clear workload is not desktop FPS. Do not infer a performance gain or change kernel scheduling without a reproducible bottleneck. No Metal 3 activation, separate suspension work or reopening the resolved battery issue.

Local focused regression: five tests executed against exact baseline Python blobs, failed before implementation and passed afterward; implementation blob e168c2b7f67e5f701125e68851e4c5721fb8c86d matches the locally tested file. Full integrated CI and physical GPU measurements remain required.
