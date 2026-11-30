// Firmware VBT parsing at driver start: checksum, BDB block walk, child
// devices and optional panel facts (eDP timings, power, backlight).
#include "kern_vbt.hpp"
#include <benchmark/benchmark.h>
#include <algorithm>
#include <vector>

using namespace XELP;
using namespace XELP::VBT;

namespace {
void w16(std::vector<uint8_t> &b, size_t at, uint16_t v) { b[at] = uint8_t(v); b[at + 1] = uint8_t(v >> 8); }
void w32(std::vector<uint8_t> &b, size_t at, uint32_t v) { w16(b, at, uint16_t(v)); w16(b, at + 2, uint16_t(v >> 16)); }

void block(std::vector<uint8_t> &b, uint8_t id, const std::vector<uint8_t> &payload) {
	b.push_back(id);
	b.push_back(uint8_t(payload.size()));
	b.push_back(uint8_t(payload.size() >> 8));
	b.insert(b.end(), payload.begin(), payload.end());
}

struct Child { uint16_t handle, type; uint8_t dvo, ddc, aux, flags, capabilities; };

// A laptop-sized VBT (about 8 KiB, BDB 250): eDP on DDI A, HDMI on DDI B,
// two USB-C DP ports, panel blocks, and unrelated blocks around them.
std::vector<uint8_t> laptopVBT() {
	constexpr size_t Stride = 40;
	const Child children[] {
		{0x0008, 0x1806, 10, 0, 0x40, 0, 0},
		{0x0002, 0x60D2, 1, 2, 0, 0, 0},
		{0x0020, 0x60D6, 11, 0, 0x50, 0, 1},
		{0x0040, 0x60D6, 13, 0, 0x60, 0, 1},
	};
	std::vector<uint8_t> b(48 + 22);
	const char signature[] = "$VBT", bdbSignature[] = "BIOS_DATA_BLOCK ";
	std::copy_n(signature, 4, b.begin());
	std::copy_n(bdbSignature, 16, b.begin() + 48);
	w16(b, 64, 250);
	w16(b, 66, 22);
	block(b, 1, std::vector<uint8_t>(64, 0x11));
	std::vector<uint8_t> general(5 + Stride * (sizeof(children) / sizeof(children[0])));
	general[4] = Stride;
	for (size_t i = 0; i < sizeof(children) / sizeof(children[0]); ++i) {
		const auto &c = children[i];
		auto at = 5 + Stride * i;
		general[at] = uint8_t(c.handle); general[at + 1] = uint8_t(c.handle >> 8);
		general[at + 2] = uint8_t(c.type); general[at + 3] = uint8_t(c.type >> 8);
		general[at + 16] = c.dvo; general[at + 19] = c.ddc; general[at + 25] = c.aux;
		general[at + 23] = c.flags; general[at + 33] = c.capabilities;
	}
	block(b, 2, general);
	for (uint8_t id = 3; id < 27; ++id)
		block(b, id, std::vector<uint8_t>(96, id));
	std::vector<uint8_t> edp(212);
	for (size_t i = 0; i < 160; ++i) edp[i] = uint8_t(i * 7);
	block(b, 27, edp);
	block(b, 40, {2, 0});
	std::vector<uint8_t> backlight(129);
	backlight[0] = 6;
	for (unsigned t = 0; t < 16; ++t) { backlight[1 + 6 * t] = 2; backlight[2 + 6 * t] = 0x50; backlight[3 + 6 * t] = 0x46; }
	block(b, 43, backlight);
	block(b, 44, std::vector<uint8_t>(56, 0));
	block(b, 52, std::vector<uint8_t>(1024, 0x52));
	block(b, 57, std::vector<uint8_t>(3000, 0x57));
	block(b, 56, std::vector<uint8_t>(2000, 0x56));
	w16(b, 68, uint16_t(b.size() - 48));
	w16(b, 22, 48);
	w16(b, 24, uint16_t(b.size()));
	w32(b, 28, 48);
	b[26] = 0;
	uint8_t sum = 0;
	for (auto v : b) sum += v;
	b[26] = uint8_t(-sum);
	return b;
}
}

static void BM_vbt_parse_laptop(benchmark::State &state) {
	const auto bytes = laptopVBT();
	const auto check = parse(bytes.data(), bytes.size(), Family::TigerLake);
	if (!check.valid() || check.present != 0x33 || !check.panel.valid) {
		state.SkipWithError("fixture VBT did not parse with panel facts");
		return;
	}
	for (auto _ : state) {
		auto ports = parse(bytes.data(), bytes.size(), Family::TigerLake);
		benchmark::DoNotOptimize(ports);
	}
	state.SetBytesProcessed(int64_t(state.iterations()) * int64_t(bytes.size()));
}
BENCHMARK(BM_vbt_parse_laptop);
