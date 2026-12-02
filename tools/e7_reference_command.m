// Hosted reference experiment only. Never install or run on the Acer.
// No private accelerator ABI, raw GPU address, second owner or capability change.
#if !defined(WEX_HOSTED_REFERENCE_SUBMISSION) || WEX_HOSTED_REFERENCE_SUBMISSION != 1
#error "This executable is restricted to the hosted reference lab"
#endif
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <dispatch/dispatch.h>
#include <stdio.h>
#include <stdlib.h>
#include "e7_command_contract.h"

static bool validBuffer(id<MTLBuffer> buffer, id<MTLDevice> device) {
    return buffer && buffer.device.registryID == device.registryID &&
           buffer.length == WEX_BYTES && buffer.storageMode == MTLStorageModeShared &&
           buffer.contents && wex_range(buffer.length, WEX_OFFSET, WEX_LENGTH);
}

static bool copyRange(id<MTLCommandBuffer> command, id<MTLBuffer> source,
                      id<MTLBuffer> destination) {
    if (!command || command.status != MTLCommandBufferStatusNotEnqueued ||
        !command.retainedReferences || source == destination ||
        !validBuffer(source, command.device) || !validBuffer(destination, command.device))
        return false;
    id<MTLBlitCommandEncoder> blit = [command blitCommandEncoder];
    if (!blit) return false;
    [blit copyFromBuffer:source sourceOffset:WEX_OFFSET toBuffer:destination
       destinationOffset:WEX_OFFSET size:WEX_LENGTH];
    [blit endEncoding];
    return true;
}

static int referenceTest(id<MTLDevice> device) {
    id<MTLSharedEvent> event = [device newSharedEvent];
    if (!event) {
        puts("REFERENCE_COMMAND_NOT_RUN; SHARED_EVENT_UNAVAILABLE");
        return 77;
    }
    if (event.signaledValue != 0) return 1;

    id<MTLCommandQueue> producerQueue = [device newCommandQueue];
    id<MTLCommandQueue> consumerQueue = [device newCommandQueue];
    if (!producerQueue || !consumerQueue || producerQueue == consumerQueue) return 1;

    id<MTLBuffer> input = [device newBufferWithLength:WEX_BYTES options:MTLResourceStorageModeShared];
    id<MTLBuffer> middle = [device newBufferWithLength:WEX_BYTES options:MTLResourceStorageModeShared];
    id<MTLBuffer> output = [device newBufferWithLength:WEX_BYTES options:MTLResourceStorageModeShared];
    if (!validBuffer(input, device) || !validBuffer(middle, device) || !validBuffer(output, device) ||
        input == middle || input == output || middle == output ||
        input.contents == middle.contents || input.contents == output.contents ||
        middle.contents == output.contents) return 1;
    wex_fill(input.contents, true);
    wex_fill(middle.contents, false);
    wex_fill(output.contents, false);
    if (wex_check(input.contents, middle.contents, output.contents)) return 1;

    id<MTLCommandBuffer> producer = [producerQueue commandBuffer];
    id<MTLCommandBuffer> consumer = [consumerQueue commandBuffer];
    if (!producer || !consumer || producer == consumer ||
        producer.status != MTLCommandBufferStatusNotEnqueued ||
        consumer.status != MTLCommandBufferStatusNotEnqueued ||
        !producer.retainedReferences || !consumer.retainedReferences ||
        producer.device.registryID != device.registryID ||
        consumer.device.registryID != device.registryID) return 1;
    if (!copyRange(producer, input, middle)) return 1;
    [producer encodeSignalEvent:event value:1];
    [consumer encodeWaitForEvent:event value:1];
    if (!copyRange(consumer, middle, output)) return 1;
    [consumer encodeSignalEvent:event value:2];

    dispatch_semaphore_t doneProducer = dispatch_semaphore_create(0);
    dispatch_semaphore_t doneConsumer = dispatch_semaphore_create(0);
    if (!doneProducer || !doneConsumer) return 1;
    [producer addCompletedHandler:^(id<MTLCommandBuffer> command) {
        (void)command;
        dispatch_semaphore_signal(doneProducer);
    }];
    [consumer addCompletedHandler:^(id<MTLCommandBuffer> command) {
        (void)command;
        dispatch_semaphore_signal(doneConsumer);
    }];
    // Both commands are fully encoded and handlers registered before commit.
    // Submit producer first to avoid waiting on work not yet admitted.
    // There is no CPU completion wait between these two submissions.
    dispatch_time_t deadline = dispatch_time(DISPATCH_TIME_NOW, 10 * NSEC_PER_SEC);
    [producer commit];
    [consumer commit];
    if (dispatch_semaphore_wait(doneProducer, deadline) != 0 ||
        dispatch_semaphore_wait(doneConsumer, deadline) != 0) {
        fputs("REFERENCE_COMMAND_TIMEOUT; NO_CANCELLATION_CLAIM; STOP\n", stderr);
        fflush(stderr);
        // No readback, resubmission, or ARC unwinding with unknown completion.
        _Exit(86);
    }
    if (producer.status != MTLCommandBufferStatusCompleted ||
        consumer.status != MTLCommandBufferStatusCompleted ||
        producer.error || consumer.error || event.signaledValue != 2) {
        fprintf(stderr, "REFERENCE_COMMAND_ERROR; producer=%lu consumer=%lu\n",
                (unsigned long)producer.status, (unsigned long)consumer.status);
        return 1;
    }
    // Shared storage, retained live resources, both terminal callbacks observed.
    // No managed-memory or IOSurface GPU coherence inference.
    if (!wex_check(input.contents, middle.contents, output.contents)) {
        fputs("REFERENCE_COMMAND_READBACK_FAIL\n", stderr);
        return 1;
    }
    puts("REFERENCE_TWO_QUEUE_BLIT_PASS; 128/128 copied bytes; guards PASS; event=2");
    puts("HOSTED_REFERENCE_ONLY; ACER_NATIVE_SCHEDULER_NOT_QUALIFIED; METAL3_NOT_QUALIFIED");
    return 0;
}

int main(void) {
    @autoreleasepool {
        NSDictionary<NSString *, NSString *> *env = NSProcessInfo.processInfo.environment;
        bool github = [env[@"GITHUB_ACTIONS"] isEqualToString:@"true"];
        bool gitlab = [env[@"GITLAB_CI"] isEqualToString:@"true"];
        if (github == gitlab || ![env[@"WEX_REFERENCE_LAB"] isEqualToString:@"1"]) {
            fputs("hosted reference mode only\n", stderr);
            return 2;
        }
        NSArray<id<MTLDevice>> *devices = MTLCopyAllDevices();
        printf("REFERENCE_DEVICE_COUNT=%lu\n", (unsigned long)devices.count);
        if (devices.count != 1) {
            puts("REFERENCE_COMMAND_NOT_RUN; DEVICE_COUNT");
            return 77;
        }
        id<MTLDevice> device = devices[0];
        bool mac2 = [device supportsFamily:MTLGPUFamilyMac2];
        bool apple7 = [device supportsFamily:MTLGPUFamilyApple7];
        printf("REFERENCE_DEVICE_PROPERTIES registry_id_present=%d mac2=%d apple7=%d unified_memory=%d\n",
               device.registryID != 0, mac2, apple7, device.hasUnifiedMemory);
        if (!device.registryID) {
            puts("REFERENCE_COMMAND_NOT_RUN; REGISTRY_ID_MISSING");
            return 77;
        }
        // Conservative reference policy, not an API requirement or capability
        // claim. Apple-family devices are not Intel ABI comparators.
        if (!mac2 && !apple7) {
            puts("REFERENCE_COMMAND_NOT_RUN; FAMILY_POLICY");
            return 77;
        }
        return referenceTest(device);
    }
}
