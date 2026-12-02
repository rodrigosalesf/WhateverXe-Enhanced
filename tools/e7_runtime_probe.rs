// SPDX-License-Identifier: BSD-3-Clause
// WEX authored control. Use the pinned upstream runtime, not a guessed SPIR-V binding ABI.
// Linux software control and explicitly selected 46A3 ANV reference. No macOS driver changes.
use metal2vulkan::library::DynamicLibrary;
use metal2vulkan::pipeline::DynamicLibraries;
use metal2vulkan::Budget;
use metal2vulkan_runtime::{
    CommandBufferStatus, ComputePipelineDescriptor, Device, DeviceOptions, DispatchType,
    FunctionDescriptor, Instance, Library, MemoryClass, StageSource,
};
use ash::vk;
use std::{error::Error, fs, path::Path, sync::mpsc, time::Duration};

const WORDS: usize = 16;
const SIZE: usize = WORDS * 4;
const GUARDED_SIZE: usize = SIZE + 16;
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
    indirect: bool,
) -> Result<(), Box<dyn Error>> {
    let state = device.new_compute_pipeline_state(desc, |samplers| {
        // No sampler appears in these authored kernels. The runtime validates the count.
        let _ = samplers;
        Ok(Vec::new())
    })?;
    let block = device.take_block(MemoryClass::Shared, 4096)?;
    let buffer = device.new_buffer(block.id, 0, GUARDED_SIZE as u64, None)?;
    let arguments = device.new_buffer(block.id, 256, 12, None)?;
    let contents = buffer.contents().ok_or("shared buffer is not host mapped")?;
    let args_ptr = arguments.contents().ok_or("indirect arguments not mapped")?;
    let args_bytes = [1u32, 1, 1].map(u32::to_le_bytes).concat();
    // SAFETY: Both mapped, nonoverlapping ranges are newly allocated; no GPU work yet.
    unsafe {
        std::ptr::write_bytes(contents.as_ptr(), 0xff, GUARDED_SIZE);
        std::ptr::copy_nonoverlapping(args_bytes.as_ptr(), args_ptr.as_ptr(), 12);
    }
    let queue = device.new_command_queue(1)?;
    let command = queue.command_buffer()?;
    let mut encoder = command.compute_command_encoder(DispatchType::Serial)?;
    encoder.set_compute_pipeline_state(&state)?;
    encoder.set_buffer(Some(&buffer), 0, 0)?;
    if indirect {
        use metal2vulkan_runtime::{Error as RuntimeError, Refusal};
        if !matches!(encoder.dispatch_threadgroups_with_indirect_buffer(&arguments, 1, [WORDS as u32, 1, 1]),
            Err(RuntimeError::Refused(Refusal::IndirectOffset { .. }))) {
            return Err("unaligned indirect arguments not rejected".into());
        }
        if !matches!(encoder.dispatch_threadgroups_with_indirect_buffer(&arguments, 4, [WORDS as u32, 1, 1]),
            Err(RuntimeError::Refused(Refusal::IndirectArgumentsPastEnd { .. }))) {
            return Err("out-of-range indirect arguments not rejected".into());
        }
        encoder.dispatch_threadgroups_with_indirect_buffer(&arguments, 0, [WORDS as u32, 1, 1])?;
    } else {
        encoder.dispatch_threadgroups([1, 1, 1], [WORDS as u32, 1, 1])?;
    }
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
    let bytes = unsafe { std::slice::from_raw_parts(contents.as_ptr(), GUARDED_SIZE) };
    let got = read_words(&bytes[..SIZE])?;
    if bytes[SIZE..].iter().any(|&b| b != 0xff) {
        return Err("output guard overwritten".into());
    }
    // SAFETY: Completion has settled both mapped ranges, and the arguments remain alive.
    let actual_args = unsafe { std::slice::from_raw_parts(args_ptr.as_ptr(), 12) };
    if actual_args != args_bytes.as_slice() {
        return Err("indirect arguments modified".into());
    }
    if got != expected {
        return Err(format!("{label}: output mismatch: got {got:?}, expected {expected:?}").into());
    }
    let dispatch = if indirect { "indirect" } else { "direct" };
    println!("{label} {dispatch}: 16/16 words PASS {got:?}; guards PASS");
    Ok(())
}

fn target_matches(software: bool, vendor: u32, device: u32, kind: vk::PhysicalDeviceType) -> bool {
    if software {
        kind == vk::PhysicalDeviceType::CPU
    } else {
        vendor == 0x8086 && device == 0x46a3 && kind == vk::PhysicalDeviceType::INTEGRATED_GPU
    }
}

#[test]
fn only_exact_physical_target_or_explicit_cpu_matches() {
    use vk::PhysicalDeviceType as Kind;
    assert!(target_matches(false, 0x8086, 0x46a3, Kind::INTEGRATED_GPU));
    assert!(!target_matches(false, 0x8086, 0x46a2, Kind::INTEGRATED_GPU));
    assert!(!target_matches(false, 0x10005, 0, Kind::CPU));
    assert!(!target_matches(false, 0x8086, 0x46a3, Kind::DISCRETE_GPU));
    assert!(!target_matches(true, 0x8086, 0x46a3, Kind::INTEGRATED_GPU));
    assert!(target_matches(true, 0x10005, 0, Kind::CPU));
}

fn cache_options(path: &Path, warm: bool) -> Result<DeviceOptions, Box<dyn Error>> {
    let meta = fs::symlink_metadata(path)?;
    if !meta.is_dir() {
        return Err("cache must be a real directory, not a symlink".into());
    }
    let nonempty = fs::read_dir(path)?.next().transpose()?.is_some();
    if warm != nonempty {
        return Err("cold cache must be empty; warm cache must be populated".into());
    }
    let mut options = DeviceOptions::default();
    options.pipeline_cache_dir = Some(path.to_path_buf());
    options.pipeline_cache_cap = Some(16 * 1024 * 1024);
    Ok(options)
}

fn run_pair(device: &Device, desc: &ComputePipelineDescriptor, expected: [u32; WORDS], label: &str)
    -> Result<(), Box<dyn Error>>
{
    run_case(device, desc, expected, label, false)?;
    run_case(device, desc, expected, label, true)
}

fn main() -> Result<(), Box<dyn Error>> {
    let args: Vec<_> = std::env::args_os().collect();
    if args.len() != 3 && args.len() != 5 {
        return Err("usage: wex_runtime_probe --software-control|--intel-46a3|--intel-46a3-preflight INPUT_DIR [CACHE_DIR cold|warm]".into());
    }
    let software = args[1] == "--software-control";
    let preflight = args[1] == "--intel-46a3-preflight";
    if !software && !preflight && args[1] != "--intel-46a3" {
        return Err("unknown execution mode".into());
    }
    if !software && !cfg!(target_os = "linux") {
        return Err("physical reference is Linux-only".into());
    }
    if (preflight && args.len() != 3) || (!software && !preflight && args.len() != 5) {
        return Err("physical execution requires explicit cache mode; preflight takes no cache".into());
    }
    let warm = args.len() == 5 && args[4] == "warm";
    if args.len() == 5 && !warm && args[4] != "cold" {
        return Err("invalid cache mode".into());
    }
    let options = if args.len() == 5 {
        cache_options(Path::new(&args[3]), warm)?
    } else {
        DeviceOptions::default()
    };
    let root = Path::new(&args[2]);
    let instance = Instance::new(&[])?;
    let (_, vk_instance) = instance.raw();
    let mut matches = Vec::new();
    for physical in instance.physical_devices()? {
        // SAFETY: The instance owns the enumerated physical handle; query only.
        let props = unsafe { vk_instance.get_physical_device_properties(physical.raw()) };
        if target_matches(software, props.vendor_id, props.device_id, props.device_type) {
            matches.push(physical);
        } else if software {
            return Err("non-CPU Vulkan device enumerated; refusing execution".into());
        }
    }
    if matches.len() != 1 {
        return Err("requested target absent or ambiguous; no fallback".into());
    }
    let physical = &matches[0];
    let props = unsafe { vk_instance.get_physical_device_properties(physical.raw()) };
    if props.api_version < vk::API_VERSION_1_2 {
        return Err("Vulkan 1.2 properties required".into());
    }
    let mut driver = vk::PhysicalDeviceDriverProperties::default();
    {
        let mut extended = vk::PhysicalDeviceProperties2::default().push_next(&mut driver);
        // SAFETY: Vulkan >=1.2, live physical device and writable pNext storage.
        unsafe { vk_instance.get_physical_device_properties2(physical.raw(), &mut extended) };
    }
    if !software && driver.driver_id != vk::DriverId::INTEL_OPEN_SOURCE_MESA {
        return Err(format!("physical 46A3 requires Mesa ANV, observed {}", driver.driver_id.as_raw()).into());
    }
    let name = unsafe { std::ffi::CStr::from_ptr(props.device_name.as_ptr()) }.to_string_lossy();
    println!("mode={} device={name} vendor=0x{:04x} device=0x{:04x} driver={} driverVersion={}",
        if software { "software" } else { "physical" }, props.vendor_id, props.device_id, driver.driver_id.as_raw(), props.driver_version);
    let caps = physical.check().map_err(|e| format!("runtime floor refused: {e}"))?;
    println!("runtime floor PASS; runtime render ICB prerequisites={}", caps.indirect_commands.is_some());
    if preflight {
        println!("PHYSICAL_PREFLIGHT_PASS; NO_SUBMISSION");
        return Ok(());
    }
    let device = Device::new(physical, options)?;
    let counters = device.counters();
    let control2 = load(root, "msl2.air", true)?;
    let control3 = load(root, "msl3.air", true)?;
    let client = load(root, "linked-consumer.metallib", false)?;
    let primary = DynamicLibrary::new(load(root, "libE7Utility.metallib", false)?, &Budget::standard())?;
    let alternate = DynamicLibrary::new(load(root, "alternate.metallib", false)?, &Budget::standard())?;
    if primary.install_name() != INSTALL_NAME || alternate.install_name() != INSTALL_NAME {
        return Err("unexpected dynamic install name".into());
    }
    let missing = descriptor(&client, DynamicLibraries::new())?;
    if device.new_compute_pipeline_state(&missing, |_| Ok(Vec::new())).is_ok() {
        return Err("missing dependency silently accepted by runtime".into());
    }
    println!("missing dependency rejected by runtime");
    // Observe the first successful pipeline separately, before any same-process
    // repeat dispatches can inflate the persistent-lowering cache counter.
    let first = descriptor(&control2, DynamicLibraries::new())?;
    let before = counters.metrics().translations_loaded;
    run_case(&device, &first, golden(19, 7), "MSL2 AIR", false)?;
    let first_loaded = counters.metrics().translations_loaded.saturating_sub(before);
    println!("first pipeline translations_loaded={first_loaded}");
    if warm && first_loaded == 0 {
        return Err("warm cache did not load the first control pipeline lowering".into());
    }
    run_case(&device, &first, golden(19, 7), "MSL2 AIR", true)?;
    run_pair(&device, &descriptor(&control3, DynamicLibraries::new())?, golden(19, 7), "MSL3 AIR")?;
    run_pair(&device, &descriptor(&client, DynamicLibraries::new().with_loaded(INSTALL_NAME, primary))?,
        golden(19, 7), "linked primary AIR")?;
    run_pair(&device, &descriptor(&client, DynamicLibraries::new().with_loaded(INSTALL_NAME, alternate))?,
        golden(23, 11), "linked alternate AIR")?;
    drop(device);
    if !instance.wait_until_devices_torn_down(Duration::from_secs(10)) {
        return Err("runtime teardown not confirmed".into());
    }
    let metrics = counters.metrics();
    println!("translations={} translations_loaded={} cache_bytes_written={}",
        metrics.translations, metrics.translations_loaded, metrics.cache_bytes_written);
    if args.len() == 5 {
        if warm && metrics.translations_loaded == 0 {
            return Err("warm cache did not load any lowering".into());
        }
        // A cold process can read its own newly persisted entries on repeated calls.
        if !warm && (metrics.translations == 0 || metrics.cache_bytes_written == 0) {
            return Err("cold cache evidence inconsistent".into());
        }
        println!("{} cache PASS", if warm { "warm" } else { "cold" });
    }
    if software {
        println!("SOFTWARE_AIR_EXECUTION_PASS; PHYSICAL_GPU_NOT_TESTED; NATIVE_METAL3_NOT_QUALIFIED");
    } else {
        println!("PHYSICAL_LINUX_AIR_EXECUTION_PASS; NATIVE_METAL3_NOT_QUALIFIED");
    }
    Ok(())
}
