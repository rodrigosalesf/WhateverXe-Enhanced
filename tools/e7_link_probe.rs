// SPDX-License-Identifier: BSD-3-Clause
// Project-owned offline experiment using metal2vulkan's public API.
// No Vulkan device, native macOS driver, GPU dispatch or feature override.
use std::{env, fs, path::Path};
use metal2vulkan::cache::PipelineArtifact;
use metal2vulkan::{
    Budget,
    device::{Device, DeviceDescription, DevicePolicy},
    error::{DiagName, Error, RuntimeInput},
    library::{DynamicLibrary, Library},
    pipeline::{ComputePipeline, ComputePipelineDescriptor, DynamicLibraries, FunctionDescriptor, StageSource},
};

fn compile(
    device: &Device,
    client: &Library,
    libraries: DynamicLibraries,
) -> Result<ComputePipeline, Error> {
    let function = FunctionDescriptor::new(client.function("e7_resource")?)
        .with_libraries(libraries);
    device.compile_compute_pipeline(
        &ComputePipelineDescriptor::new(StageSource::Function(function)),
        &Budget::standard(),
    )
}

fn load(path: &str) -> Result<Library, Box<dyn std::error::Error>> {
    let meta = fs::metadata(path)?;
    if !meta.is_file() || meta.len() == 0 || meta.len() > 1_048_576 {
        return Err("invalid bounded library input".into());
    }
    Ok(Library::parse(&fs::read(path)?)?)
}

fn write_words(path: &Path, pipeline: &ComputePipeline) -> std::io::Result<()> {
    let bytes: Vec<u8> = pipeline.stage.spirv.iter()
        .flat_map(|word| word.to_le_bytes()).collect();
    if bytes.is_empty() || bytes.len() > 16 * 1024 * 1024 {
        return Err(std::io::Error::new(std::io::ErrorKind::InvalidData, "invalid SPIR-V size"));
    }
    fs::write(path, bytes)
}

fn main() -> Result<(), Box<dyn std::error::Error>> {
    let args: Vec<String> = env::args().collect();
    if args.len() != 7 {
        return Err("usage: wex_link_probe PROFILE CONTROL CLIENT LIBRARY ALTERNATE OUTPUT_DIR".into());
    }
    let description = DeviceDescription::from_khronos_json(&fs::read_to_string(&args[1])?, None)?;
    let device = Device::from_queries(description, DevicePolicy::RESIDENT_TABLES)?;
    let control = Library::from_air(&fs::read(&args[2])?)?;
    let client = load(&args[3])?;
    let primary = DynamicLibrary::new(load(&args[4])?, &Budget::standard())?;
    let alternate = DynamicLibrary::new(load(&args[5])?, &Budget::standard())?;
    let install_name = "libE7Utility.metallib";
    if primary.install_name() != install_name || alternate.install_name() != install_name {
        return Err("unexpected library install name".into());
    }
    let out = Path::new(&args[6]);
    fs::create_dir(out)?;
    let reference = compile(&device, &control, DynamicLibraries::new())?;
    write_words(&out.join("control.spv"), &reference)?;
    // RED: reproduce the exact CLI missing-dependency refusal.
    let expected = Error::NeedsInput(RuntimeInput::DynamicLibrary {
        install_name: DiagName::new(install_name),
    });
    match compile(&device, &client, DynamicLibraries::new()) {
        Err(error) if error == expected => println!("PASS missing named dependency rejected"),
        Err(error) => return Err(format!("different negative control: {error}").into()),
        Ok(_) => return Err("missing dependency silently accepted".into()),
    }
    // GREEN: use the actual supplied library and native linked AIR.
    let linked = compile(&device, &client,
        DynamicLibraries::new().with_loaded(install_name, primary))?;
    write_words(&out.join("linked.spv"), &linked)?;
    println!("PASS named dependency resolved");
    let different = compile(&device, &client,
        DynamicLibraries::new().with_loaded(install_name, alternate))?;
    write_words(&out.join("alternate.spv"), &different)?;
    if linked.key == different.key || linked.stage.spirv == different.stage.spirv {
        return Err("changed implementation not reflected in translation".into());
    }
    println!("PASS different implementation changes translation and key");
    // Alternative translator cache contract, NOT Apple MTLBinaryArchive.
    let bytes = linked.to_bytes();
    let cached = ComputePipeline::from_bytes_for_key(&bytes, &linked.key, &device)?;
    if cached != linked {
        return Err("cache roundtrip differs".into());
    }
    if ComputePipeline::from_bytes_for_key(&bytes, &different.key, &device).is_ok() {
        return Err("cache accepted wrong dependency key".into());
    }
    println!("PASS cache roundtrip and dependency-key miss");
    println!("NO_GPU_EXECUTION; NO_NATIVE_METAL3_QUALIFICATION");
    Ok(())
}
