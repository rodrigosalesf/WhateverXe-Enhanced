// Tiger Lake host-scheduler CSB intake. Qualified host path installs donor hooks.
// Contract: Intel TGL PRM vol.8 / vol.2c and Linux v6.12 execlists CSB handling.
#ifndef kern_tgl_csb_hpp
#define kern_tgl_csb_hpp

#include <stdint.h>
#include <stddef.h>

namespace TGLCSB {
constexpr uint32_t Capacity = 12;
constexpr uint32_t ResetIndex = Capacity - 1;
constexpr uint32_t CatchupLimit = 2;
constexpr uint64_t Sentinel = UINT64_MAX;

inline bool catchupEnabled(const uint8_t *property, size_t length) {
    return property && length == 4 && property[0] == 1 &&
        property[1] == 0 && property[2] == 0 && property[3] == 0;
}

// Mask only the Gen11+ read/write fields defined in intel_lrc_reg.h.
// r92's broad 0xffff mask also cleared bits15:12 (observed 7 -> 0),
// after which HWSP and indexed-MMIO events appeared one slot apart.
// Preserve the other fields; their TGL meaning is not established here.
constexpr uint32_t pointerResetWrite(uint32_t index) {
	return 0x0F0F0000U | (index << 8) | index;
}

// S0ix can reset the MMIO pointer while retaining the HWSP pointer. For
// a quiesced wake, align both write pointers and the read pointer, leaving
// bits 7:4 unmasked. Ordinary initialization preserves the HWSP nibble.
constexpr uint32_t wakePointerResetWrite(uint32_t index) {
    return pointerResetWrite(index) | 0xF0000000U | (index << 12);
}

// TGL format only; Xe_HP has different bit positions. A context identity has
// both an 11-bit ID and a 6-bit submission counter. Never infer lite restore
// from the ID alone, or from a zero low nibble in the donor's translated flags.
struct Identity {
	uint16_t id;
	uint8_t counter;
	bool idle() const { return id == 0x7FF; }
	bool operator==(const Identity &other) const {
		return id == other.id && counter == other.counter;
	}
};

enum class Kind : uint8_t {
	Invalid, IdleToActive, PreemptToIdle, IdlePreempt,
	NewQueueComplete, NewQueueWait, NewQueuePreempt, LiteRestore,
	ElementComplete, ElementWait,
	ActiveToIdleComplete, ActiveToIdleWait, ActiveToIdlePreempt
};

struct Event {
	uint64_t raw;
	Identity away, to;
	uint8_t detail, waitDetail, engineClass, engineInstance;
	bool newQueue, semaphoreWaitMode;
	Kind kind {Kind::Invalid};
};

// Intel TGL PRM vol.8 Context Status table, cases1..10. This classifies the
// immutable raw sample only. It DOES NOT retire work, alter pending queues,
// normalize identities, or select a legacy handler. In particular preempt to
// idle must not be turned into new-queue promotion or inferred completion.
inline Event classify(uint64_t raw) {
	const auto lo = static_cast<uint32_t>(raw);
	const auto hi = static_cast<uint32_t>(raw >> 32);
	Event event {raw,
		{static_cast<uint16_t>((hi >> 15) & 0x7FF), static_cast<uint8_t>(hi >> 26)},
		{static_cast<uint16_t>((lo >> 15) & 0x7FF), static_cast<uint8_t>(lo >> 26)},
		static_cast<uint8_t>(hi & 15), static_cast<uint8_t>((hi >> 5) & 127),
		static_cast<uint8_t>((lo >> 3) & 7), static_cast<uint8_t>((lo >> 6) & 63),
		(lo & 1) != 0, (lo & 4) != 0, Kind::Invalid};
	if (raw == Sentinel)
		return event;
	if (event.newQueue) {
		if (event.away.idle()) {
			// PRM3 switch detail is X; no active context can be retired.
			if (event.to.idle()) event.kind = Kind::IdlePreempt;
			else if (!event.detail) event.kind = Kind::IdleToActive;
		} else if (event.to.idle()) {
			if (event.detail <= 5) event.kind = Kind::PreemptToIdle;
		} else if (event.away == event.to) {
			// PRM7 switch detail is N/A; same submission continues.
			event.kind = Kind::LiteRestore;
		} else if (!event.detail) event.kind = Kind::NewQueueComplete;
		else if (event.detail <= 4) event.kind = Kind::NewQueueWait;
		else if (event.detail == 5) event.kind = Kind::NewQueuePreempt;
	} else if (!event.away.idle()) {
		if (event.to.idle()) {
			if (!event.detail) event.kind = Kind::ActiveToIdleComplete;
			else if (event.detail <= 4) event.kind = Kind::ActiveToIdleWait;
			else if (event.detail == 5) event.kind = Kind::ActiveToIdlePreempt;
		} else if (!(event.away == event.to)) {
			if (!event.detail) event.kind = Kind::ElementComplete;
			else if (event.detail <= 4) event.kind = Kind::ElementWait;
		}
	}
	return event;
}

struct LegacyEntry { uint32_t flags, identity; };

// Preserve the exact donor entry ABI, but derive every field from ONE snapshot.
// A handler is selected from Event::kind, never BSF(flags & 15). This conversion
// is not permission to dispatch: the raw identity and queue state need validation.
inline LegacyEntry legacyEntry(const Event &event) {
	const uint32_t lo = static_cast<uint32_t>(event.raw);
	const uint32_t hi = static_cast<uint32_t>(event.raw >> 32);
	const bool awayValid = !event.away.idle(), toValid = !event.to.idle();
	const bool sameSubmission = event.away == event.to;
	uint32_t flags = !awayValid && toValid ? 1 : 0;
	if (event.detail == 5 || (awayValid && event.newQueue)) flags |= 2;
	if (awayValid && toValid && !sameSubmission && !event.newQueue) flags |= 4;
	if (awayValid && !toValid && !event.newQueue) flags |= 8;
	if (awayValid && !event.detail) flags |= 0x10;
	if (event.detail == 1) flags |= 0x20;
	if (event.detail == 2) flags |= 0x40;
	if (event.detail == 3) flags |= 0x100;
	if (event.detail == 4) flags |= 0x80;
	if (awayValid && sameSubmission) flags |= 0x8000;
	flags |= (lo & 4) << 9;
	const uint32_t identity = ((lo & 0xF8) << 26) | ((lo << 10) & 0x3F0000)
		| ((hi >> 3) & 0x1F800000) | ((hi >> 10) & 0xFFE0) | ((hi >> 12) & 7);
	return {flags, identity};
}

enum class Handler : uint8_t {
	Invalid, IdleToActive, NewQueue, ElementSwitch, ActiveToIdle,
	IdlePreempt, IncompleteToIdle, IncompleteElementSwitch
};

// The native handlers retain detail4 in their dependency wait queue and skip
// queue-capacity retirement. Only qualify signal mode; polling switches and
// other unfinished causes require separate evidence. The caller also checks
// owner flags: 0x18000 disables that native wait-queue path.
inline bool nativeSemaphoreWait(const Event &event) {
	return event.detail == 4 && event.semaphoreWaitMode &&
		(event.kind == Kind::ActiveToIdleWait || event.kind == Kind::ElementWait);
}

inline Handler handlerFor(const Event &event) {
	switch (event.kind) {
		case Kind::IdleToActive: return Handler::IdleToActive;
		case Kind::NewQueueComplete: case Kind::NewQueueWait:
		case Kind::NewQueuePreempt: case Kind::LiteRestore: return Handler::NewQueue;
		case Kind::ElementComplete: return Handler::ElementSwitch;
		case Kind::ElementWait: return nativeSemaphoreWait(event)
			? Handler::ElementSwitch : Handler::IncompleteElementSwitch;
		case Kind::ActiveToIdleComplete: return Handler::ActiveToIdle;
		case Kind::IdlePreempt: return Handler::IdlePreempt;
		// Existing ActiveToIdle retires work for waits other than semaphore wait;
		// existing Preempted promotes a pending bank. Neither is a general handler
		// for these cases. They need explicit unfinished-work/idle accounting.
		case Kind::ActiveToIdleWait: return nativeSemaphoreWait(event)
			? Handler::ActiveToIdle : Handler::IncompleteToIdle;
		case Kind::ActiveToIdlePreempt:
		case Kind::PreemptToIdle: return Handler::IncompleteToIdle;
		case Kind::Invalid: return Handler::Invalid;
	}
	return Handler::Invalid;
}

enum class Error : uint8_t { None, NotInitialized, InvalidPointer, Unavailable, Rejected, ConflictingSample, ReentrantDrain, ResetDuringDrain };
enum class Source : uint8_t { HWSP, RetriedHWSP, MMIO, Conflicting };

struct Sample {
	uint64_t raw {Sentinel};
	uint32_t index {};
	uint8_t retries {};
	Source source {Source::HWSP};
};

struct State {
	uint32_t head {ResetIndex};
	Error error {Error::NotInitialized};
	// Under the existing native serialization only; not a cross-CPU lock.
	bool draining {};
	bool initializing {}; // same native serialization, never a cross-CPU lock
};

// The callback may latch a more specific error while reentering the same
// serialized ring. Preserve that first error ahead of a generic rejection.
constexpr Error callbackOutcome(Error latched, bool accepted) {
    return latched != Error::None ? latched :
        (accepted ? Error::None : Error::Rejected);
}

// A native submit may occur inside a healthy drain callback. Never
// submit through a failed or half-initialized CSB, and never implicitly
// clear a sticky error by retrying initialization on that path.
inline bool submissionAllowed(const State &state) {
    return !state.initializing && state.error==Error::None && state.head<Capacity;
}

// Requalify the same initialized generation after submit preparation.
// This uses existing native serialization; it is not a cross-CPU lock.
inline bool submissionStillOwned(bool sameStreamer,bool hardwareReady,
                                 uint64_t generation,uint64_t currentGeneration,
                                 const State &state) {
    return sameStreamer && hardwareReady && generation==currentGeneration &&
        submissionAllowed(state);
}

// Opt-in RCS posting-read experiment inspired by i915 TGL promotion
// workaround. Only the already validated descriptor register, existing
// counted render wake scope and nonfailed initialized scheduler qualify.
// It never returns an event or changes any queue/head/retirement state.
inline bool postingReadEligible(bool enabled,bool owner,unsigned engine,uint32_t reg,
                               const State &state,bool hardwareReady) {
    return enabled && owner && engine==0 && reg==0x23a0U &&
        hardwareReady && submissionAllowed(state);
}
// Recheck admission at the last possible point, under the same native
// serialization and counted render wake. An inaccessible ACK or missing
// render ACK must not issue the experimental pointer read. No wake/reset.
template<class Ack,class Post>
inline bool postingRead(bool qualified,Ack ack,Post post) {
    if(!qualified)return false;
    const auto value=ack();
    if(value==UINT32_MAX || !(value&2U))return false;
    post();
    return true;
}
// Offset relative to the first CSB MMIO bank, not the engine base.
constexpr uint32_t mmioOffset(uint32_t index) {
	return index < 6 ? index * 8 : 0x50 + (index - 6) * 8;
}

// PVS V547/V560 marks below are restricted to reviewed callback-boundary
// checks. Callbacks can latch a sticky error via the same serialized State;
// keep the guards, including the defensive initial-fence overlap. The
// tgl_csb_guard_mutants host test exercises these boundaries independently.
// Caller holds the streamer's existing serialization and has quiesced the GPU.
// IO resetPointers must use the masked register write and a posting read;
// false denotes inaccessible MMIO. Flush
// must finish CPU writes to HWSP. It must NOT reset contexts or retire work.
// The native reset's context ownership operations still have to run separately.
template<class IO>
bool initialize(State &state, IO &io) {
	// A nested reset must not destroy the ring while its native handler is
	// running. The caller must own native quiescence/serialization.
	if (state.draining) {
		if (state.error == Error::None) state.error = Error::ResetDuringDrain;
		return false;
	}
	// Forcewake/MMIO and CPU callbacks must not recursively initialize
	// the same ring. Latch failure without altering the native head.
	if (state.initializing) {
		if (state.error == Error::NotInitialized || state.error == Error::None)
			state.error = Error::Unavailable;
		return false;
	}
	struct InitScope {
		bool &active;
		explicit InitScope(bool &flag) : active(flag) { active=true; }
		~InitScope() { active=false; }
	} scope(state.initializing);
	state.error = Error::NotInitialized;
	auto reset = [&] {
		const bool ok=io.resetPointers(ResetIndex);
		if(!ok && state.error==Error::NotInitialized)
			state.error=Error::Unavailable;
		return ok && state.error==Error::NotInitialized;
	};
	if(!reset())return false;
	io.writeTail(ResetIndex);
	if(state.error!=Error::NotInitialized)return false;
	for (uint32_t i = 0; i < Capacity; ++i) {
		io.writeEntry(i, Sentinel);
		if(state.error!=Error::NotInitialized)return false; //-V547
	}
	io.flushEntriesAndTail();
	if(state.error!=Error::NotInitialized || !reset())return false; //-V560
	state.head = ResetIndex;
	state.error = Error::None;
	return true;
}

// Native wake runs before the graphics engine reestablishes 12-entry mode
// and HWS_PGA. Prepare only the CPU/DMA storage under native serialization.
template<class IO>
bool prepareDeferredWake(State &state, IO &io) {
    if (state.draining || state.initializing) return false;
    io.writeTail(ResetIndex);
    for (uint32_t i = 0; i < Capacity; ++i) io.writeEntry(i, Sentinel);
    io.flushEntriesAndTail();
    state.head = ResetIndex;
    state.error = Error::None;
    return true;
}

// IO readEntry is one aligned 64-bit HWSP load. nowNs is monotonic; delayUs(1)
// must not sleep while an interrupt lock is held. Both a time limit and a poll
// limit bound retry; this is at most ten 1us delays, not a wall-clock guarantee.
// IO readMMIO64 uses the indexed register pair, NEVER the FIFO/pop register.
template<class IO>
Sample readSample(uint32_t index, IO &io, const State *state = nullptr) {
	// Stop subsequent IO after a nested reset/drain latches failure.
	// The outer serialized drain owns the sticky error and admission.
	const auto failed = [&] { return state && state->error != Error::None; };
	Sample sample;
	sample.index = index;
	if (index >= Capacity || failed())
		return sample;
	sample.raw = io.readEntry(index);
	if (sample.raw != Sentinel || failed())
		return sample;
	const uint64_t start = io.nowNs();
	if (failed()) return sample;
	while (sample.raw == Sentinel && sample.retries < 10) {
		const uint64_t elapsed = io.nowNs() - start;
		if (failed()) return sample;
		if (elapsed >= 10000)
			break;
		io.delayUs(1);
		if (failed()) return sample;
		++sample.retries;
		sample.raw = io.readEntry(index);
		if (failed()) return sample;
	}
	sample.source = Source::RetriedHWSP;
	if (sample.raw == Sentinel) {
		sample.source = Source::MMIO;
		sample.raw = io.readMMIO64(mmioOffset(index));
		if (failed()) return sample;
		// A late HWSP publication can become visible during the indexed
		// MMIO read. If both paths now present different non-sentinel
		// values, neither is qualified for dispatch. Do not overwrite it.
		io.readFence();
		if (failed()) return sample;
		const auto late = io.readEntry(index);
		if (late != Sentinel) {
			if (sample.raw == Sentinel) {
				// The indexed register was not yet available, but DMA has
				// published a fresh slot after the sentinel poll. Prefer it.
				sample.raw = late;
				sample.source = Source::RetriedHWSP;
			} else if (late != sample.raw) {
				sample.source = Source::Conflicting;
			}
		}
	}
	return sample;
}

// readTail returns a decoded index (low 4 bits for the MMIO pointer path).
// readFence must order the tail load before the first entry load (x86 lfence).
// accept consumes the immutable Sample, validates identity/queue ownership, and
// then dispatches the native handler. False means terminal inconsistency: the
// caller must take a justified native failure/reset path, never retry dispatch.
// This helper neither translates an event nor chooses a native handler.
// Pre-admission is read-only and happens before poisoning the HWSP slot or
// changing the software/native head. Rejection remains sticky; never replay
// an event or dispatch later work before a qualified reset.
template<class IO, class Admission, class Consumer, class AllowCatchup>
Error drain(State &state, IO &io, Admission &admit, Consumer &accept,
            AllowCatchup allowCatchup, uint32_t &caughtUp) {
	caughtUp = 0;
	// A same-ring drain during initialization must invalidate the outer
	// transaction, not merely return its transient NotInitialized status.
	// Keep any earlier terminal error and do not read or acknowledge IO.
	if (state.initializing) {
		if (state.error == Error::NotInitialized || state.error == Error::None)
			state.error = Error::Unavailable;
		return state.error;
	}
	if (state.error != Error::None)
		return state.error;
	// A native callback must not recursively drain the same engine. Do not
	// wait, report success, or authorize a second consumer. Preserve the
	// first error for the outer caller. Native cross-CPU serialization is
	// still required; this guard deliberately does not replace it.
	if (state.draining)
		return state.error = Error::ReentrantDrain;
	struct DrainScope {
		bool &active;
		explicit DrainScope(bool &flag) : active(flag) { active = true; }
		~DrainScope() { active = false; }
	} scope(state.draining);
	// Reject corrupt software state before any device read or ForceWake.
	if (state.head >= Capacity)
		return state.error = Error::InvalidPointer;
	uint32_t tail = io.readTail();
	if (state.error != Error::None) //-V547
		return state.error;
	if (tail >= Capacity)
		return state.error = Error::InvalidPointer;
	if (state.head == tail)
		return Error::None;
	io.readFence();
	if (state.error != Error::None) //-V547
		return state.error;
	uint32_t remaining = ResetIndex;
	bool catchingUp = false;
	while (remaining) {
		if (state.head == tail) {
			if (catchingUp) break;
			const bool allowed = allowCatchup();
			if (state.error != Error::None) return state.error; //-V547
			if (!allowed) break;
			// Check once for work published while handling the first batch.
			// Leave an invalid or empty second snapshot for the normal
			// interrupt path. It is not evidence to acknowledge a slot.
			tail = io.readTail();
			if (state.error != Error::None) return state.error; //-V547
			if (tail >= Capacity || state.head == tail) break;
			io.readFence();
			if (state.error != Error::None) return state.error; //-V547
			catchingUp = true;
			if (remaining > CatchupLimit) remaining = CatchupLimit;
		} else if (catchingUp) {
			// The first additional native handler may have changed the
			// pointer source or the accelerator's ownership.
			const bool allowed = allowCatchup();
			if (state.error != Error::None) return state.error; //-V547
			if (!allowed) break;
		}
		const uint32_t next = state.head + 1 == Capacity ? 0 : state.head + 1;
		// Additional work may only use a published HWSP entry. If DMA
		// has not written it yet, leave it to the next native dispatch.
		const auto sample = catchingUp ? Sample{io.readEntry(next), next} : readSample(next, io, &state);
		// A nested reset/drain during an IO operation latches the first
		// failure. Never let admission or a later read error overwrite it.
		if (state.error != Error::None) //-V547
			return state.error;
		if (sample.source == Source::Conflicting)
			return state.error = Error::ConflictingSample;
		if (sample.raw == Sentinel) {
			if (catchingUp) break;
			return state.error = Error::Unavailable;
		}
		const bool admitted = admit(sample);
		const Error admissionError = callbackOutcome(state.error, admitted);
		if (admissionError != Error::None)
			return state.error = admissionError;
		// Admission can take time. A DMA publication after the indexed
		// fallback's first cross-check must not be overwritten by a
		// conflicting MMIO value. Keep the accepted HWSP fast path unchanged.
		if (sample.source == Source::MMIO) {
			io.readFence();
			if (state.error != Error::None) return state.error; //-V547
			const auto late = io.readEntry(next);
			if (state.error != Error::None) return state.error; //-V547
			if (late != Sentinel && late != sample.raw)
				return state.error = Error::ConflictingSample;
		}
		// Poison BEFORE dispatch can submit more GPU work and cause slot reuse.
		// The integration must preserve the submission-side write barrier.
		io.writeEntry(next, Sentinel);
		if (state.error != Error::None) //-V547
			return state.error;
		state.head = next;
		const bool accepted = accept(sample);
		const Error consumerError = callbackOutcome(state.error, accepted);
		if (consumerError != Error::None)
			return state.error = consumerError;
		--remaining;
		if (catchingUp) ++caughtUp;
	}
	return Error::None;
}

template<class IO, class Admission, class Consumer>
Error drain(State &state, IO &io, Admission &admit, Consumer &accept) {
	uint32_t unused = 0;
	return drain(state, io, admit, accept, [] { return false; }, unused);
}

// Legacy CPU harnesses exercise the original post-consumption callback
// contract. Kernel callers must use the explicit admission overload.
template<class IO, class Consumer>
Error drain(State &state, IO &io, Consumer &accept) {
	auto admit = [](const Sample &) { return true; };
	return drain(state, io, admit, accept);
}
}
#endif
