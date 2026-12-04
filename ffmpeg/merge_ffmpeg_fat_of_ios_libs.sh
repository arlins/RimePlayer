#!/bin/bash

# ==================== User Configuration ====================
# Define multiple source directories containing .a files (e.g., ios_arm64, ios_sim_arm64, ios_sim_x86_64)

SCRIPT_DIR=$(cd "$(dirname "$0")" && pwd)
cd "$SCRIPT_DIR"
echo $(pwd)

INPUT_DIRS=(
    "./build/ffmpeg-ios-arm64/lib"
    "./build/ffmpeg-ios-x86/lib"
)

# Output directory for universal (fat) libraries
OUTPUT_DIR="./build/ffmpeg-ios-universal/lib"
# ============================================================

# Create output directory
mkdir -p "${OUTPUT_DIR}"

echo "=== Starting FFmpeg Multi-Architecture Library Merge ==="
echo "Output Directory: ${OUTPUT_DIR}"
echo "--------------------------------------------------"

# Check if input directories exist and are valid
for dir in "${INPUT_DIRS[@]}"; do
    if [ ! -d "$dir" ]; then
        echo "Error: Input directory not found: $dir"
        exit 1
    fi
done

# Counters
success_count=0
fail_count=0

# Use the first directory as reference to scan all .a files
base_dir="${INPUT_DIRS[0]}"

for file_path in "${base_dir}"/*.a; do
    [ -e "$file_path" ] || continue
    
    filename=$(basename "$file_path")
    lipo_args=()
    missing_file=false
    
    # Collect the same .a file from all specified input directories
    for dir in "${INPUT_DIRS[@]}"; do
        target_file="${dir}/${filename}"
        if [ -f "$target_file" ]; then
            lipo_args+=("${target_file}")
        else
            echo "Skip: ${filename} not found in ${dir}"
            missing_file=true
            break
        fi
    done
    
    # If the file exists in all input directories, perform lipo merge
    if [ "$missing_file" = false ]; then
        output_file="${OUTPUT_DIR}/${filename}"
        echo "Merging: ${filename} ..."
        
        lipo -create -output "${output_file}" "${lipo_args[@]}"
        
        if [ $? -eq 0 ]; then
            echo "  -> Success: ${output_file}"
            ((success_count++))
        else
            echo "  -> Failed: lipo merge error"
            ((fail_count++))
        fi
    fi
done

echo "--------------------------------------------------"
echo "=== Merge Completed ==="
echo "Successfully merged: ${success_count} files"
if [ $fail_count -gt 0 ]; then
    echo "Failed merges: ${fail_count} files"
fi
echo "Result saved to: ${OUTPUT_DIR}"