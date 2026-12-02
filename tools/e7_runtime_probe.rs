// SPDX-License-Identifier: BSD-3-Clause
// WEX authored control. Use the pinned upstream runtime, not a guessed SPIR-V binding ABI.
// Linux CPU ICD only. No Metal device, kernel modifications, capability claims or physical GPU.
use metal2vulkan::library::DynamicLibrary;
use metal2vulkan::pipeline::DynamicLibraries;
use metal2vulkan::Budget;
use metal2vulkan_runtime::{
    CommandBufferStatus, ComputePipelineDescriptor, Device, DeviceOptions, DispatchType,
    FunctionDescriptor, Instance, Library, MemoryClass, StageSource,
};
use std::{error::Error, fs, path::Path, sync::mpsc, time::Duration};

const WORDS: usize = 16;
const SIZE: usize = WORDS * 4;
const INSTALL_NAME: &str = "libE7Utility.metallib";

fn golden(multiplier: u32, offset: u32) -> [u32; WORDS] {
    std::array::from_fn(|i| i as u32 * multiplier + offset)
}

fn read_words(bytes: &[u8]) -> Result<[u32; WORDS], &'static str> {
    if bytes.len() != SIZE {
        return Err("unexpected output length");
    }
    Ok(std::array::from_fn(|i| {
        u32::from_le_bytes(bytes[4 * i..4 * i + 4].try_into().expect("exact four bytes"))
    }))
}

#[test]
fn oracle_rejects_wrong_linked_implementation_and_sentinel() {
    let expected = golden(19, 7);
    assert_eq!(expected[0], 7);
    assert_eq!(expected[15], 292);
    assert_eq!(golden(23, 11)[15], 356);
    assert_ne!(expected, golden(23, 11));
    assert_ne!(expected, [u32::MAX; WORDS]);
}

#[test]
fn output_decoder_rejects_truncated_and_oversized_buffers() {
    assert!(read_words(&[0; SIZE - 1]).is_err());
    assert!(read_words(&[0; SIZE + 1]).is_err());
    let bytes: Vec<u8> = golden(19, 7).iter().flat_map(|w| w.to_le_bytes()).collect();
    assert_eq!(read_words(&bytes).unwrap(), golden(19, 7));
}

fn load(root: &Path, name: &str, air: bool) -> Result<Library, Box<dyn Error>> {
    let path = root.join(name);
    let info = fs::symlink_metadata(&path)?;
    if !info.is_file() || info.len() == 0 || info.len() > 1_048_576 {
        return Err("invalid bounded input".into());
    }
    let bytes = fs::read(path)?;
    if bytes.len() as u64 != info.len() {
        return Err("input changed during read".into());
    }
    if air {
        Ok(Library::from_air(&bytes)?)
    } else {
        Ok(Library::parse(&bytes)?)
    }
}

fn descriptor(library: &Library, libs: DynamicLibraries) -> Result<ComputePipelineDescriptor, Box<dyn Error>> {
    let function = FunctionDescriptor::new(library.function("e7_resource")?).with_libraries(libs);
    Ok(ComputePipelineDescriptor::new(StageSource::Function(function)))
}

fn run_case(
    device: &Device,
    desc: &ComputePipelineDescriptor,
    expected: [u32; WORDS],
    label: &str,
) -> Result<(), Box<dyn Error>> {
    let state = device.new_compute_pipeline_state(desc, |samplers| {
        // No sampler appears in these authored kernels. The runtime validates the count.
        let _ = samplers;
        Ok(Vec::new())
    })?;
    let block = device.take_block(MemoryClass::Shared, SIZE as u64)?;
    let buffer = device.new_buffer(block.id, 0, SIZE as u64, None)?;
    let contents = buffer.contents().ok_or("shared buffer is not host mapped")?;
    // SAFETY: The freshly created buffer owns a mapped SIZE-byte range, with no GPU work yet.
    unsafe { std::ptr::write_bytes(contents.as_ptr(), 0xff, SIZE) };
    let queue = device.new_command_queue(1)?;
    let command = queue.command_buffer()?;
    let mut encoder = command.compute_command_encoder(DispatchType::Serial)?;
    encoder.set_compute_pipeline_state(&state)?;
    encoder.set_buffer(Some(&buffer), 0, 0)?;
    encoder.dispatch_threadgroups([1, 1, 1], [WORDS as u32, 1, 1])?;
    encoder.end_encoding();
    command.commit()?;
    // A bounded host wait. Never unwind and destroy live objects after a timeout.
    let (tx, rx) = mpsc::sync_channel(1);
    let worker = std::thread::spawn(move || {
        let result = command.wait_until_completed();
        let status = command.status();
        let _ = tx.send((result, status));
    });
    match rx.recv_timeout(Duration::from_secs(10)) {
        Ok((Ok(()), CommandBufferStatus::Completed)) => {}
        other => {
            eprintln!("{label}: completion refused or timed out: {other:?}");
            std::process::exit(86);
        }
    }
    worker.join().map_err(|_| "completion thread panicked")?;
    // SAFETY: The same mapped range is alive. Completion settles Shared memory for host reads.
    let bytes = unsafe { std::slice::from_raw_parts(contents.as_ptr(), SIZE) };
    let got = read_words(bytes)?;
    if got != expected {
        return Err(format!("{label}: output mismatch: got {got:?}, expected {expected:?}").into());
    }
    println!("{label}: 16/16 words PASS {got:?}");
    Ok(())
}

fn main() -> Result<(), Box<dyn Error>> {
    let args: Vec<_> = std::env::args_os().collect();
    if args.len() != 3 || args[1] != "--software-control" {
        return Err("usage: wex_runtime_probe --software-control INPUT_DIR".into());
    }
    let root = Path::new(&args[2]);
    let instance = Instance::new(&[])?;
    let (_, vk_instance) = instance.raw();
    let mut cpus = Vec::new();
    for physical in instance.physical_devices()? {
        // SAFETY: The instance owns this enumerated physical handle; query only.
        let props = unsafe { vk_instance.get_physical_device_properties(physical.raw()) };
        if props.device_type == ash::vk::PhysicalDeviceType::CPU {
            cpus.push(physical);
        } else {
            return Err("non-CPU Vulkan device enumerated; refusing execution".into());
        }
    }
    if cpus.len() != 1 {
        return Err("expected exactly one CPU Vulkan device".into());
    }
    let physical = &cpus[0];
    let props = unsafe { vk_instance.get_physical_device_properties(physical.raw()) };
    println!("software-only device={:?} vendor=0x{:04x} device=0x{:04x}", props.device_name, props.vendor_id, props.device_id);
    physical.check().map_err(|e| format!("runtime floor refused: {e}"))?;
    println!("runtime floor PASS");
    let device = Device::new(physical, DeviceOptions::default())?;
    let control2 = load(root, "msl2.air", true)?;
    let control3 = load(root, "msl3.air", true)?;
    let client = load(root, "linked-consumer.metallib", false)?;
    let primary = DynamicLibrary::new(load(root, "libE7Utility.metallib", false)?, &Budget::standard())?;
    let alternate = DynamicLibrary::new(load(root, "alternate.metallib", false)?, &Budget::standard())?;
    if primary.install_name() != INSTALL_NAME || alternate.install_name() != INSTALL_NAME {
        return Err("unexpected dynamic install name".into());
    }
    // The previous offline API experiment establishes the exact typed missing-dependency
    // refusal. Here require the runtime not to make a pipeline without the library.
    let missing = descriptor(&client, DynamicLibraries::new())?;
    if device.new_compute_pipeline_state(&missing, |_| Ok(Vec::new())).is_ok() {
        return Err("missing dependency silently accepted by runtime".into());
    }
    println!("missing dependency rejected by runtime");
    run_case(&device, &descriptor(&control2, DynamicLibraries::new())?, golden(19, 7), "MSL2 AIR")?;
    run_case(&device, &descriptor(&control3, DynamicLibraries::new())?, golden(19, 7), "MSL3 AIR")?;
    run_case(&device, &descriptor(&client, DynamicLibraries::new().with_loaded(INSTALL_NAME, primary))?,
        golden(19, 7), "linked primary AIR")?;
    run_case(&device, &descriptor(&client, DynamicLibraries::new().with_loaded(INSTALL_NAME, alternate))?,
        golden(23, 11), "linked alternate AIR")?;
    drop(device);
    if !instance.wait_until_devices_torn_down(Duration::from_secs(10)) {
        return Err("runtime teardown not confirmed".into());
    }
    println!("SOFTWARE_AIR_EXECUTION_PASS; PHYSICAL_GPU_NOT_TESTED; NATIVE_METAL3_NOT_QUALIFIED");
    Ok(())
}
