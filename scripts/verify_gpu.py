"""Build the optional SDL GPU extension and a consumer outside the game checkout."""
from datetime import datetime, timedelta, timezone
import json
import os
import re
from pathlib import Path
import shutil
from tempfile import TemporaryDirectory

from engine_kit import ROOT, run
from storage_policy import is_local, write_keep


def main():
    now = datetime.now(timezone.utc)
    report = ROOT / 'build/scratch' / f'gpu-{now:%Y%m%d-%H%M%S-%f}'
    if not is_local(report):
        raise ValueError('GPU verification requires a local report directory')
    report.mkdir(parents=True)
    write_keep(report, reason='Standalone GPU tests and consumer logs', expires=(now+timedelta(days=30)).date())
    print(report, flush=True)
    env = os.environ.copy()
    for key in ('CPATH', 'CPLUS_INCLUDE_PATH', 'C_INCLUDE_PATH'):
        env.pop(key, None)
    with TemporaryDirectory(prefix='forzero-gpu-') as tmp:
        base = Path(tmp).resolve()
        if base.is_relative_to(ROOT):
            raise ValueError('Use a temporary directory outside the checkout')
        source = base/'gpu'
        for name in ('CMakeLists.txt', 'device.cpp', 'upload.cpp', 'include/gpu/device.hpp',
                     'include/gpu/upload.hpp', 'scene.cpp', 'include/gpu/scene.hpp',
                     'include/gpu/indexed_draw.hpp', 'example/indexed_draw.cpp',
                     'include/gpu/dynamic.hpp', 'dynamic.cpp', 'example/dynamic.cpp',
                     'fsr1/easu.frag.glsl', 'fsr1/rcas.frag.glsl', 'fsr1/ffx_a.h', 'fsr1/ffx_fsr1.h',
                     'include/gpu/post.hpp', 'post.cpp', 'example/post.cpp',
                     'example/post.vert.glsl', 'example/post.frag.glsl',
                     'example/post_output.frag.glsl', 'example/post_temporal.frag.glsl',
                     'include/gpu/motion.hpp', 'example/motion.cpp',
                     'include/gpu/velocity.hpp', 'velocity.cpp', 'velocity.frag.glsl', 'example/velocity.cpp',
                     'include/gpu/object_velocity.hpp', 'object_velocity.cpp', 'object_velocity.vert.glsl',
                     'object_velocity.frag.glsl', 'example/object_velocity.cpp',
                     'include/gpu/caster.hpp', 'caster.cpp', 'example/caster.cpp',
                     'example/caster.vert.glsl', 'example/caster.frag.glsl',
                     'include/gpu/reflection.hpp', 'reflection.cpp', 'example/reflection.cpp',
                     'include/gpu/light_field.hpp', 'light_field.cpp', 'example/light_field.cpp',
                     'example/light_field.vert.glsl', 'example/light_field.frag.glsl', 'example/light_inject.frag.glsl',
                     'example/light_cached.frag.glsl',
                     'include/gpu/shadow.hpp', 'shadow.cpp', 'example/shadow.cpp',
                     'include/gpu/surface.hpp', 'surface.cpp', 'example/surface.cpp',
                     'example/surface.vert.glsl', 'example/surface.frag.glsl',
                     'example/consumer/CMakeLists.txt', 'example/consumer/main.cpp',
                     'example/consumer/sample.frag.glsl',
                     'example/readback.hpp', 'example/upload.cpp', 'example/triangle.cpp',
                     'example/triangle.vert.glsl', 'example/triangle.frag.glsl'):
            original = ROOT/'src/gpu'/name
            if not is_local(original):
                raise ValueError(f'Non-local source {original}')
            (source/name).parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(original, source/name)
        try:
            for mode, project in [('standalone', source), ('consumer', source/'example/consumer')]:
                build = base / (mode+'-build')
                run(['cmake', '-S', str(project), '-B', str(build), '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release',
                     '-DCMAKE_EXPORT_COMPILE_COMMANDS=ON', '-DFORZERO_GPU_VELOCITY=ON'], base, report, mode+'-configure', env)
                run(['cmake', '--build', str(build), '--parallel', '2'], base, report, mode+'-build', env)
                commands = json.loads((build/'compile_commands.json').read_bytes())
                for entry in commands:
                    if not Path(entry['file']).resolve().is_relative_to(source):
                        raise ValueError(f"Unexpected compiler input {entry['file']}")
                if mode == 'standalone':
                    log = run(['ctest', '--test-dir', str(build), '--no-tests=error', '-V'],
                              base, report, 'standalone-tests', env)
                    tests = (b'gpu_upload', b'gpu_first_frame', b'gpu_indexed_draw', b'gpu_surface',
                             b'gpu_dynamic', b'gpu_post', b'gpu_motion', b'gpu_shadow', b'gpu_reflection', b'gpu_caster', b'gpu_light_field',
                             b'gpu_velocity', b'gpu_object_velocity')
                    passed = set(re.findall(rb'(?m)^\s*\d+/\d+ Test\s+#\d+: (gpu_\w+)\s+\.+\s+Passed\b', log))
                    missing = set(tests) - passed
                    if missing:
                        raise RuntimeError(f'GPU tests missing or not passed: {sorted(missing)}')
                else:
                    run([str(build/('consumer.exe' if os.name == 'nt' else 'consumer')), str(build)],
                        base, report, 'consumer-run', env)
                print(mode, 'passed', flush=True)
        except Exception:
            shutil.copytree(base, report/'failed', symlinks=True)
            raise


if __name__ == '__main__':
    main()
