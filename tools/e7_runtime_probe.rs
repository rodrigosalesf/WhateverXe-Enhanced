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
    wait_for_completion(command, label)?;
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

fn wait_for_completion(command: metal2vulkan_runtime::CommandBuffer, label: &str)
    -> Result<(), Box<dyn Error>>
{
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
    Ok(())
}

// A restricted host-authored list, not a GPU-generated Metal ICB.
// Its draws inherit one pipeline and one immutable index buffer. No DGC token
// stream, native ICB capability or physical GPU admission is involved.
const RENDER_WIDTH: usize = 8;
const RENDER_HEIGHT: usize = 4;
const ROW_BYTES: usize = 256;
const IMAGE_BYTES: usize = ROW_BYTES * RENDER_HEIGHT;
const READBACK_BYTES: usize = IMAGE_BYTES + 16;
const RED: [u8; 4] = [255, 0, 0, 255];
const BLUE: [u8; 4] = [0, 0, 255, 255];

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
struct DrawSlot {
    x: u32,
    index_count: u32,
}

fn select_draws(
    slots: &[Option<DrawSlot>],
    start: usize,
    count: usize,
) -> Result<Vec<DrawSlot>, &'static str> {
    let end = start.checked_add(count).ok_or("draw range overflow")?;
    if slots.len() > 64 || end > slots.len() {
        return Err("draw range outside bounded list");
    }
    let mut selected = Vec::with_capacity(count);
    for draw in slots[start..end].iter().flatten() {
        if draw.index_count != 3 || draw.x > RENDER_WIDTH as u32 - 2 {
            return Err("draw outside fixed index or scissor bounds");
        }
        selected.push(*draw);
    }
    Ok(selected)
}

#[test]
fn selected_draws_preserve_order_and_skip_reset_slots() {
    let a = DrawSlot { x: 0, index_count: 3 };
    let b = DrawSlot { x: 4, index_count: 3 };
    let outside = DrawSlot { x: 6, index_count: 3 };
    let slots = [Some(outside), Some(a), None, Some(b), Some(outside)];
    assert_eq!(select_draws(&slots, 1, 3).unwrap(), vec![a, b]);
    assert!(select_draws(&slots, 5, 0).unwrap().is_empty());
    assert!(select_draws(&slots, 4, 2).is_err());
    assert!(select_draws(&slots, usize::MAX, 2).is_err());
    assert!(select_draws(&slots, 6, 0).is_err());
    assert!(select_draws(&[Some(DrawSlot { x: 7, index_count: 3 })], 0, 1).is_err());
    assert!(select_draws(&[Some(DrawSlot { x: 0, index_count: 4 })], 0, 1).is_err());
    assert!(select_draws(&[None; 65], 0, 0).is_err());
}

fn verify_render_pixels(bytes: &[u8]) -> Result<Vec<u8>, Box<dyn Error>> {
    if bytes.len() != READBACK_BYTES {
        return Err("render readback length mismatch".into());
    }
    let mut pixels = Vec::with_capacity(RENDER_WIDTH * RENDER_HEIGHT * 4);
    for y in 0..RENDER_HEIGHT {
        let row = &bytes[y * ROW_BYTES..(y + 1) * ROW_BYTES];
        for x in 0..RENDER_WIDTH {
            let expected = if x < 2 || (4..6).contains(&x) { RED } else { BLUE };
            let got = &row[x * 4..x * 4 + 4];
            if got != expected.as_slice() {
                return Err(format!("render pixel ({x},{y}) mismatch: {got:?} != {expected:?}").into());
            }
            pixels.extend_from_slice(got);
        }
        if row[RENDER_WIDTH * 4..].iter().any(|&b| b != 0xff) {
            return Err("render row padding overwritten".into());
        }
    }
    if bytes[IMAGE_BYTES..].iter().any(|&b| b != 0xff) {
        return Err("render readback guard overwritten".into());
    }
    Ok(pixels)
}

#[test]
fn render_oracle_rejects_empty_draw_wrong_color_and_padding() {
    let mut data = vec![0xff; READBACK_BYTES];
    for y in 0..RENDER_HEIGHT {
        for x in 0..RENDER_WIDTH {
            let at = y * ROW_BYTES + x * 4;
            let value = if x < 2 || (4..6).contains(&x) { RED } else { BLUE };
            data[at..at + 4].copy_from_slice(&value);
        }
    }
    assert_eq!(verify_render_pixels(&data).unwrap().len(), RENDER_WIDTH * RENDER_HEIGHT * 4);
    let mut wrong = data.clone();
    wrong[..4].copy_from_slice(&BLUE);
    assert!(verify_render_pixels(&wrong).is_err());
    let mut padding = data.clone();
    padding[RENDER_WIDTH * 4] = 0;
    assert!(verify_render_pixels(&padding).is_err());
    data[IMAGE_BYTES] = 0;
    assert!(verify_render_pixels(&data).is_err());
    assert!(verify_render_pixels(&data[..IMAGE_BYTES]).is_err());
}

fn run_render_replay(
    device: &Device,
    library: &Library,
    indirect: bool,
    texture_index: u32,
) -> Result<Vec<u8>, Box<dyn Error>> {
    use metal2vulkan::metal::{IndexType, PixelFormat, PrimitiveTopologyClass, PrimitiveType,
        TextureType, TextureUsage};
    use metal2vulkan_runtime::{BufferLayout, ClearColor, ColorAttachmentDescriptor, IndexBuffer,
        LoadAction, RenderPassDescriptor, RenderPipelineDescriptor, ScissorRect, StorageMode,
        StoreAction, TextureDescriptor, TexturePlace};

    let mut descriptor = RenderPipelineDescriptor::new(StageSource::Function(
        FunctionDescriptor::new(library.function("e7_replay_vertex")?)));
    descriptor.fragment = Some(StageSource::Function(
        FunctionDescriptor::new(library.function("e7_replay_fragment")?)));
    descriptor.color_attachments[0] = Some(ColorAttachmentDescriptor::new(PixelFormat::RGBA8Unorm));
    descriptor.input_primitive_topology = PrimitiveTopologyClass::Triangle;
    // This path is explicitly NOT an ICB pipeline.
    descriptor.support_indirect_command_buffers = false;
    let pipeline = device.new_render_pipeline_state(&descriptor, |_| Ok(Vec::new()))?;

    let mut tex_desc = TextureDescriptor::new(TextureType::Type2D, PixelFormat::RGBA8Unorm,
        RENDER_WIDTH as u32, RENDER_HEIGHT as u32);
    tex_desc.storage_mode = StorageMode::Private;
    tex_desc.usage = TextureUsage::RENDER_TARGET;
    // Render-target color attachments require a granted texture index even
    // without SHADER_READ/SHADER_WRITE usage. Reproduce the observed refusal
    // before allocating the valid attachment; neither call submits a draw.
    use metal2vulkan_runtime::{Error as RuntimeError, Refusal};
    if !matches!(device.new_texture(&tex_desc, None),
        Err(RuntimeError::Refused(Refusal::TextureIndex { index: None }))) {
        return Err("unindexed color target did not return the expected refusal".into());
    }
    let target = device.new_texture(&tex_desc, Some(texture_index))?;
    if target.gpu_resource_id().index != texture_index {
        return Err("render target resource index mismatch".into());
    }

    let block = device.take_block(MemoryClass::Shared, 4096)?;
    let index = device.new_buffer(block.id, 0, 6, None)?;
    let args = device.new_buffer(block.id, 256, 20, None)?;
    let output = device.new_buffer(block.id, 512, READBACK_BYTES as u64, None)?;
    let ip = index.contents().ok_or("index buffer not mapped")?;
    let ap = args.contents().ok_or("render arguments not mapped")?;
    let op = output.contents().ok_or("render readback not mapped")?;
    let index_bytes = [0u16, 1, 2].map(u16::to_le_bytes).concat();
    let argument_bytes = [3u32, 1, 0, 0, 0].map(u32::to_le_bytes).concat();
    // SAFETY: disjoint newly allocated host-visible ranges, no submissions yet.
    unsafe {
        std::ptr::copy_nonoverlapping(index_bytes.as_ptr(), ip.as_ptr(), index_bytes.len());
        std::ptr::copy_nonoverlapping(argument_bytes.as_ptr(), ap.as_ptr(), argument_bytes.len());
        std::ptr::write_bytes(op.as_ptr(), 0xff, READBACK_BYTES);
    }

    let slots = [
        Some(DrawSlot { x: 6, index_count: 3 }), // outside requested range
        Some(DrawSlot { x: 0, index_count: 3 }),
        None, // reset/empty slot
        Some(DrawSlot { x: 4, index_count: 3 }),
        Some(DrawSlot { x: 6, index_count: 3 }), // outside requested range
    ];
    let selected = select_draws(&slots, 1, 3)?;
    let mut pass = RenderPassDescriptor::default();
    pass.color_attachments[0].texture = Some(target.clone());
    pass.color_attachments[0].load_action = LoadAction::Clear;
    pass.color_attachments[0].store_action = StoreAction::Store;
    pass.color_attachments[0].clear_color = ClearColor::new(0.0, 0.0, 1.0, 1.0);
    let queue = device.new_command_queue(1)?;
    let command = queue.command_buffer()?;
    let mut enc = command.render_command_encoder(&pass)?;
    enc.set_render_pipeline_state(&pipeline)?;
    let indices = IndexBuffer { buffer: &index, offset: 0, index_type: IndexType::UInt16 };
    if indirect {
        use metal2vulkan_runtime::{Error as RuntimeError, Refusal};
        if !matches!(enc.draw_indexed_primitives_indirect(PrimitiveType::Triangle, indices, &args, 1),
            Err(RuntimeError::Refused(Refusal::IndirectOffset { .. }))) {
            return Err("unaligned render indirect argument not rejected".into());
        }
        if !matches!(enc.draw_indexed_primitives_indirect(PrimitiveType::Triangle, indices, &args, 4),
            Err(RuntimeError::Refused(Refusal::IndirectArgumentsPastEnd { .. }))) {
            return Err("out-of-range render indirect argument not rejected".into());
        }
    }
    for draw in selected {
        enc.set_scissor_rect(ScissorRect { x: u64::from(draw.x), y: 0,
            width: 2, height: RENDER_HEIGHT as u64 });
        if indirect {
            enc.draw_indexed_primitives_indirect(PrimitiveType::Triangle, indices, &args, 0)?;
        } else {
            enc.draw_indexed_primitives(PrimitiveType::Triangle, draw.index_count, indices, 1, 0, 0)?;
        }
    }
    enc.end_encoding();
    let mut blit = command.blit_command_encoder()?;
    blit.copy_from_texture_to_buffer(&target, TexturePlace::default(),
        [RENDER_WIDTH as u32, RENDER_HEIGHT as u32, 1], &output,
        BufferLayout { offset: 0, bytes_per_row: ROW_BYTES as u64,
            bytes_per_image: IMAGE_BYTES as u64 })?;
    blit.end_encoding();
    let label = if indirect { "render indirect" } else { "render direct" };
    wait_for_completion(command, label)?;
    // SAFETY: completion settles the shared ranges; all three buffers are retained here.
    let actual = unsafe { std::slice::from_raw_parts(op.as_ptr(), READBACK_BYTES) };
    let actual_indices = unsafe { std::slice::from_raw_parts(ip.as_ptr(), index_bytes.len()) };
    let actual_args = unsafe { std::slice::from_raw_parts(ap.as_ptr(), argument_bytes.len()) };
    if actual_indices != index_bytes.as_slice() || actual_args != argument_bytes.as_slice() {
        return Err("render input buffer changed".into());
    }
    let pixels = verify_render_pixels(actual)?;
    println!("{label}: 32/32 pixels PASS; range/reset slots and guards PASS");
    Ok(pixels)
}

// Bounded GPU-produced indirect dispatch arguments and producer/consumer visibility.
// The authored producer always writes either [1,1,1] or the initial zero counts
// remain; no externally supplied dispatch dimensions are accepted.
#[derive(Clone, Copy, Debug)]
enum SyncMode {
    Serial,
    ConcurrentBarrier,
    SeparateEncoders,
}

fn verify_sync_output(bytes: &[u8], expected: [u32; WORDS])
    -> Result<(), Box<dyn Error>>
{
    if bytes.len() != GUARDED_SIZE {
        return Err("sync buffer length mismatch".into());
    }
    if read_words(&bytes[..SIZE])? != expected {
        return Err("sync buffer values mismatch".into());
    }
    if bytes[SIZE..].iter().any(|&byte| byte != 0xff) {
        return Err("sync buffer guard overwritten".into());
    }
    Ok(())
}

#[test]
fn sync_oracle_rejects_stale_producer_and_overwritten_guard() {
    let input = golden(5, 3);
    let expected = input.map(|v| v * 7 + 11);
    let mut bytes = vec![0xff; GUARDED_SIZE];
    assert!(verify_sync_output(&bytes, expected).is_err());
    for (word, value) in bytes[..SIZE].chunks_exact_mut(4).zip(expected) {
        word.copy_from_slice(&value.to_le_bytes());
    }
    assert!(verify_sync_output(&bytes, expected).is_ok());
    bytes[SIZE] = 0;
    assert!(verify_sync_output(&bytes, expected).is_err());
    assert!(verify_sync_output(&bytes[..SIZE], expected).is_err());
}

fn run_sync_case(
    device: &Device,
    library: &Library,
    mode: SyncMode,
) -> Result<(), Box<dyn Error>> {
    let producer_desc = ComputePipelineDescriptor::new(StageSource::Function(
        FunctionDescriptor::new(library.function("e7_sync_produce")?)));
    let consumer_desc = ComputePipelineDescriptor::new(StageSource::Function(
        FunctionDescriptor::new(library.function("e7_sync_consume")?)));
    let producer = device.new_compute_pipeline_state(&producer_desc, |_| Ok(Vec::new()))?;
    let consumer = device.new_compute_pipeline_state(&consumer_desc, |_| Ok(Vec::new()))?;
    let block = device.take_block(MemoryClass::Shared, 4096)?;
    let data = device.new_buffer(block.id, 0, GUARDED_SIZE as u64, None)?;
    let args = device.new_buffer(block.id, 256, 28, None)?;
    let output = device.new_buffer(block.id, 512, GUARDED_SIZE as u64, None)?;
    let readback = device.new_buffer(block.id, 768, GUARDED_SIZE as u64, None)?;
    let dp = data.contents().ok_or("sync producer not mapped")?;
    let ap = args.contents().ok_or("sync arguments not mapped")?;
    let op = output.contents().ok_or("sync consumer not mapped")?;
    let rp = readback.contents().ok_or("sync readback not mapped")?;
    // SAFETY: four non-overlapping newly allocated shared ranges; no GPU work yet.
    unsafe {
        std::ptr::write_bytes(dp.as_ptr(), 0xff, GUARDED_SIZE);
        std::ptr::write_bytes(ap.as_ptr(), 0xff, 28);
        std::ptr::write_bytes(ap.as_ptr(), 0, 12);
        std::ptr::write_bytes(op.as_ptr(), 0xff, GUARDED_SIZE);
        std::ptr::write_bytes(rp.as_ptr(), 0xff, GUARDED_SIZE);
    }
    let queue = device.new_command_queue(1)?;
    let command = queue.command_buffer()?;
    let dispatch = match mode {
        SyncMode::ConcurrentBarrier => DispatchType::Concurrent,
        _ => DispatchType::Serial,
    };
    let mut enc = command.compute_command_encoder(dispatch)?;
    enc.set_compute_pipeline_state(&producer)?;
    enc.set_buffer(Some(&data), 0, 0)?;
    enc.set_buffer(Some(&args), 0, 1)?;
    enc.dispatch_threadgroups([1, 1, 1], [WORDS as u32, 1, 1])?;
    match mode {
        SyncMode::SeparateEncoders => {
            enc.end_encoding();
            enc = command.compute_command_encoder(DispatchType::Serial)?;
        }
        SyncMode::ConcurrentBarrier => enc.memory_barrier(),
        SyncMode::Serial => {}
    }
    enc.set_compute_pipeline_state(&consumer)?;
    enc.set_buffer(Some(&data), 0, 0)?;
    enc.set_buffer(Some(&output), 0, 1)?;
    enc.dispatch_threadgroups_with_indirect_buffer(&args, 0, [WORDS as u32, 1, 1])?;
    enc.end_encoding();
    let mut blit = command.blit_command_encoder()?;
    blit.copy_from_buffer_to_buffer(&output, 0, &readback, 0, SIZE as u64)?;
    blit.end_encoding();
    let label = match mode {
        SyncMode::Serial => "serial hazards",
        SyncMode::ConcurrentBarrier => "explicit barrier",
        SyncMode::SeparateEncoders => "encoder boundary",
    };
    wait_for_completion(command, label)?;
    // SAFETY: confirmed completion makes the retained shared ranges readable.
    let input = unsafe { std::slice::from_raw_parts(dp.as_ptr(), GUARDED_SIZE) };
    let arguments = unsafe { std::slice::from_raw_parts(ap.as_ptr(), 28) };
    let result = unsafe { std::slice::from_raw_parts(op.as_ptr(), GUARDED_SIZE) };
    let copied = unsafe { std::slice::from_raw_parts(rp.as_ptr(), GUARDED_SIZE) };
    let expected_input = golden(5, 3);
    let expected_output = expected_input.map(|v| v * 7 + 11);
    verify_sync_output(input, expected_input)?;
    verify_sync_output(result, expected_output)?;
    verify_sync_output(copied, expected_output)?;
    let expected_args = [1u32, 1, 1].map(u32::to_le_bytes).concat();
    if arguments[..12] != expected_args || arguments[12..].iter().any(|&b| b != 0xff) {
        return Err("GPU-produced indirect arguments or guard mismatch".into());
    }
    println!("{label}: 16/16 words PASS; producer, indirect arguments, blit and guards PASS");
    Ok(())
}

fn main() -> Result<(), Box<dyn Error>> {
    let args: Vec<_> = std::env::args_os().collect();
    if args.len() != 3 && args.len() != 5 {
        return Err("usage: wex_runtime_probe --software-control|--software-render|--software-sync|--intel-46a3|--intel-46a3-preflight INPUT_DIR [CACHE_DIR cold|warm]".into());
    }
    let render_only = args[1] == "--software-render";
    let sync_only = args[1] == "--software-sync";
    let software = args[1] == "--software-control" || render_only || sync_only;
    if (render_only || sync_only) && args.len() != 3 {
        return Err("software render/sync takes only an input directory".into());
    }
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
    if sync_only {
        let lib = load(root, "sync-chain.metallib", false)?;
        for mode in [SyncMode::Serial, SyncMode::ConcurrentBarrier, SyncMode::SeparateEncoders] {
            run_sync_case(&device, &lib, mode)?;
        }
        drop(device);
        if !instance.wait_until_devices_torn_down(Duration::from_secs(10)) {
            return Err("sync teardown not confirmed".into());
        }
        println!("SOFTWARE_SYNC_CHAIN_PASS; NATIVE_SCHEDULER_NOT_QUALIFIED");
        return Ok(());
    }
    if render_only {
        let lib = load(root, "render-replay.metallib", false)?;
        // Grants last for the device lifetime. Use distinct live indices;
        // never recycle a descriptor that may still be held by the runtime.
        let grant = device.grant_indices(metal2vulkan_runtime::IndexClass::Texture, 1, 2)?;
        let direct = run_render_replay(&device, &lib, false, grant.first)?;
        let indirect = run_render_replay(&device, &lib, true, grant.first + 1)?;
        if direct != indirect {
            return Err("direct/indirect render readback differs".into());
        }
        drop(device);
        if !instance.wait_until_devices_torn_down(Duration::from_secs(10)) {
            return Err("render teardown not confirmed".into());
        }
        println!("SOFTWARE_RENDER_REPLAY_PASS; DGC_NOT_USED; NATIVE_ICB_NOT_QUALIFIED");
        return Ok(());
    }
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
