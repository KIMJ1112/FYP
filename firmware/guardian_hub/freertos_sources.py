Import("env")

from pathlib import Path


project_dir = Path(env.subst("$PROJECT_DIR"))
kernel_dir = project_dir / "third_party" / "FreeRTOS-Kernel"
kernel_include = kernel_dir / "include"
port_dir = kernel_dir / "portable" / "GCC" / "ARM_CM4F"

env.Append(CPPPATH=[str(kernel_include), str(port_dir), str(project_dir / "include")])
env.Append(LINKFLAGS=["-mfpu=fpv4-sp-d16", "-mfloat-abi=hard"])
env.BuildSources(
    str(Path(env.subst("$BUILD_DIR")) / "FreeRTOSKernel"),
    str(kernel_dir),
    src_filter=(
        "+<tasks.c> +<list.c> +<queue.c> +<timers.c> +<event_groups.c> +<stream_buffer.c> "
        "+<portable/GCC/ARM_CM4F/port.c> +<portable/MemMang/heap_4.c>"
    ),
)

common_dir = project_dir.parent / "common"
for module in ("protocol", "control"):
    source_dir = common_dir / module / "src"
    env.BuildSources(
        str(Path(env.subst("$BUILD_DIR")) / "common" / module),
        str(source_dir),
    )
