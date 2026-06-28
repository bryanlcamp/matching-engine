#!/bin/bash

set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="${SCRIPT_DIR}/build"

OS_TYPE="Unknown"
if [[ "$OSTYPE" == "darwin"* ]]; then
  OS_TYPE="Mac"
  export SDKROOT=$(xcrun --show-sdk-path)
  export CC=clang
  export CXX=clang++
elif [[ "$OSTYPE" == "linux-gnu"* ]]; then
  OS_TYPE="Linux"
elif [[ "$OSTYPE" == "msys"* ]] || [[ "$OSTYPE" == "cygwin"* ]] || [[ "$OSTYPE" == "win32"* ]]; then
  OS_TYPE="Windows"
fi

print_usage() {
  echo "Usage: ./build.sh [clean | init | MatchingEngine | tests]"
  echo ""
  echo "Commands:"
  echo "  clean           Purge the existing build directory cache"
  echo "  init            Initialize the CMake project layout configuration"
  echo "  MatchingEngine  Compile the high-performance MatchingEngine target application"
  echo "  tests           Compile the GoogleTest unit validation testing binary suites"
}

execute_clean() {
  echo "[INFO] Commencing cache purge on build directories..."
  if [ -d "${BUILD_DIR}" ]; then
    rm -rf "${BUILD_DIR}"
    echo "[INFO] Existing build directory scrubbed completely."
  else
    echo "[INFO] No existing build cache detected. Skipping step."
  fi
}

execute_init() {
  echo "[INFO] Running CMake structural configuration phase on platform: [${OS_TYPE}]..."
  mkdir -p "${BUILD_DIR}"
  
  # Added standard lookup prefixes to ensure local package managers (like Homebrew) 
  # map local GoogleTest installs instantly on your MacBook Air or Windows boxes.
  cmake -B "${BUILD_DIR}" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_PREFIX_PATH="/opt/homebrew;/usr/local"
    
  echo "[INFO] Project layout initialization complete."
}

execute_compile() {
  local target_app=$1
  if [ ! -d "${BUILD_DIR}" ]; then
    echo "[WARN] Build layout uninitialized. Running automated init phase first..."
    execute_init
  fi

  local num_cores=1
  if [ "${OS_TYPE}" == "Mac" ]; then
    num_cores=$(sysctl -n hw.ncpu)
  elif [ "${OS_TYPE}" == "Linux" ]; then
    num_cores=$(nproc 2>/dev/null || echo 1)
  elif [ "${OS_TYPE}" == "Windows" ]; then
    num_cores=$(echo $NUMBER_OF_PROCESSORS || echo 1)
  fi

  echo "[INFO] Compiling targeted module [${target_app}] across ${num_cores} CPU lanes..."
  
  if [ "${OS_TYPE}" == "Windows" ]; then
    # Fixed: Safe formatting for Windows MSVC parallel flags compiler expansion passes
    cmake --build "${BUILD_DIR}" --target "${target_app}" --config Release -- /m:"${num_cores}" 2>/dev/null || \
    cmake --build "${BUILD_DIR}" --target "${target_app}" --config Release
  else
    cmake --build "${BUILD_DIR}" --target "${target_app}" --config Release -- -j"${num_cores}"
  fi
  
  echo "[INFO] Execution complete. Target [${target_app}] compiled successfully."
}

if [ $# -eq 0 ]; then
  echo "[ERROR] Missing command flags."
  print_usage
  exit 1
fi

case "$1" in
  clean)
    execute_clean
    ;;
  init)
    execute_init
    ;;
  MatchingEngine)
    # Fixed: Maps the script execution command directly to the CMake target layout identifier
    execute_compile "MatchingEngineApp"
    ;;
  tests)
    # Added: Allows junior devs to compile testing files easily via terminal execution hooks
    execute_compile "MatchingEngineTests"
    ;;
  *)
    echo "[ERROR] Invalid execution target specified: $1"
    print_usage
    exit 1
    ;;
esac