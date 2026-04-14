#!/usr/bin/env bash
# Скрипт для установки всех зависимостей проекта sdrLessons.
# Используется когда проект получен как zip-архив (без .git),
# и команда "git submodule update --init --recursive" не работает.
#
# Запуск: chmod +x setup_deps.sh && ./setup_deps.sh

set -e  # Остановиться при любой ошибке

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
THIRDPARTY_DIR="$SCRIPT_DIR/thirdparty"
NPROC=$(nproc)

RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
NC='\033[0m'

log_info()  { echo -e "${GREEN}[INFO]${NC}  $1"; }
log_warn()  { echo -e "${YELLOW}[WARN]${NC}  $1"; }
log_error() { echo -e "${RED}[ERROR]${NC} $1"; }

# ─────────────────────────────────────────────
# 1. Системные пакеты
# ─────────────────────────────────────────────
log_info "Устанавливаем системные зависимости..."

sudo apt-get update -qq

# Базовые инструменты сборки
sudo apt-get install -y \
    git cmake g++ make \
    python3-pip python3-setuptools python3-numpy swig libpython3-dev

# Зависимости libiio
sudo apt-get install -y \
    libxml2 libxml2-dev bison flex libcdk5-dev \
    libusb-1.0-0-dev libaio-dev pkg-config \
    libavahi-common-dev libavahi-client-dev

# Зависимости GUI (imgui + implot)
sudo apt-get install -y \
    libsdl2-dev libgl1-mesa-dev libglew-dev

# FFTW3
sudo apt-get install -y \
    libfftw3-dev libfftw3-single3

log_info "Системные зависимости установлены."

# ─────────────────────────────────────────────
# Вспомогательная функция: клонировать если папка пуста
# clone_if_empty <dir> <url> <branch>
# ─────────────────────────────────────────────
clone_if_empty() {
    local dir="$1"
    local url="$2"
    local branch="$3"

    if [ -d "$dir" ] && [ "$(ls -A "$dir" 2>/dev/null)" ]; then
        log_warn "$dir уже существует и не пуст — пропускаем клонирование."
    else
        log_info "Клонируем $url (ветка: $branch) -> $dir"
        mkdir -p "$dir"
        git clone --depth 1 --branch "$branch" "$url" "$dir"
    fi
}

# ─────────────────────────────────────────────
# 2. imgui (docking ветка)
# ─────────────────────────────────────────────
clone_if_empty "$THIRDPARTY_DIR/imgui" \
    "https://github.com/ocornut/imgui.git" \
    "docking"

# ─────────────────────────────────────────────
# 3. implot
# ─────────────────────────────────────────────
clone_if_empty "$THIRDPARTY_DIR/implot" \
    "https://github.com/epezent/implot.git" \
    "master"

# ─────────────────────────────────────────────
# 4. SoapySDR — клонируем и собираем+устанавливаем
# ─────────────────────────────────────────────
clone_if_empty "$THIRDPARTY_DIR/SoapySDR" \
    "https://github.com/TelecomDep/SoapySDR.git" \
    "soapy-sdr-0.8.1"

log_info "Собираем SoapySDR..."
cd "$THIRDPARTY_DIR/SoapySDR"
mkdir -p build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j"$NPROC"
sudo make install
sudo ldconfig
cd "$SCRIPT_DIR"

# ─────────────────────────────────────────────
# 5. libiio
# ─────────────────────────────────────────────
clone_if_empty "$THIRDPARTY_DIR/libiio" \
    "https://github.com/TelecomDep/libiio.git" \
    "v0.24"

log_info "Собираем libiio..."
cd "$THIRDPARTY_DIR/libiio"
mkdir -p build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j"$NPROC"
sudo make install
sudo ldconfig
cd "$SCRIPT_DIR"

# ─────────────────────────────────────────────
# 6. libad9361-iio
# ─────────────────────────────────────────────
clone_if_empty "$THIRDPARTY_DIR/libad9361-iio" \
    "https://github.com/TelecomDep/libad9361-iio.git" \
    "v0.3"

log_info "Собираем libad9361-iio..."
cd "$THIRDPARTY_DIR/libad9361-iio"
mkdir -p build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j"$NPROC"
sudo make install
sudo ldconfig
cd "$SCRIPT_DIR"

# ─────────────────────────────────────────────
# 7. SoapyPlutoSDR
# ─────────────────────────────────────────────
clone_if_empty "$THIRDPARTY_DIR/SoapyPlutoSDR" \
    "https://github.com/TelecomDep/SoapyPlutoSDR.git" \
    "sdr_gadget_timestamping"

log_info "Собираем SoapyPlutoSDR..."
cd "$THIRDPARTY_DIR/SoapyPlutoSDR"
mkdir -p build && cd build
cmake .. -DCMAKE_BUILD_TYPE=Release
make -j"$NPROC"
sudo make install
sudo ldconfig
cd "$SCRIPT_DIR"

# ─────────────────────────────────────────────
# 8. Собираем сам проект
# ─────────────────────────────────────────────
log_info "Собираем проект sdrLessons..."
mkdir -p "$SCRIPT_DIR/build"
cd "$SCRIPT_DIR/build"
cmake ..
make -j"$NPROC"

log_info ""
log_info "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━"
log_info "  Всё готово! Запуск: ./build/main <uri>"
log_info "  Пример:     ./build/main usb:1.4.5"
log_info "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━"
