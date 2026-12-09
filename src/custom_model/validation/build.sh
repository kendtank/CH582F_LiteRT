#!/usr/bin/env bash
set -euo pipefail

project_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
cd "$project_root"
resource_dir="build/custom-model-validation/resources"
mkdir -p "$resource_dir"

for variant in dual baseline optimized; do
    printf '正在构建 %s\n' "$variant"
    target=size
    if [[ "$variant" == dual ]]; then
        target=all
    fi
    # Relink even when objects are current, so every log has a resource report.
    if ! make -j"${JOBS:-6}" -W "$project_root/Makefile" EXAMPLE=custom_model_validation OPT=O2 \
        VALIDATION_SIZE="$variant" "$target" > "$resource_dir/$variant.log" 2>&1; then
        tail -n 30 "$resource_dir/$variant.log"
        exit 1
    fi
    rg '^\s*(FLASH|RAM):' "$resource_dir/$variant.log"
done
printf '烧录文件 %s/obj/custom_model_validation/O2/dual/CH582F_LiteRT.hex\n' "$project_root"
