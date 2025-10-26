#!/bin/bash

# Скрипт для статической сборки проекта

echo "🚀 Starting static build..."

# Для Ubuntu/Debian
sudo apt-get update
sudo apt-get install -y \
    libboost-system-dev \
    libboost-filesystem-dev \
    libcurl4-openssl-dev \
    libssl-dev \
    zlib1g-dev

# Для статических библиотек Boost может потребоваться:
sudo apt-get install -y libboost-all-dev

# Или компиляция Boost из исходников со статическими библиотеками

# Создаем директорию для статической сборки
mkdir -p build_static
cd build_static

# Настройка CMake для статической сборки
cmake .. \
    -DCMAKE_EXE_LINKER_FLAGS="-static -static-libgcc -static-libstdc++" \
    -DBoost_USE_STATIC_LIBS=ON \
    -DBUILD_SHARED_LIBS=OFF

# Сборка
make -j$(nproc)

# Проверяем, что бинарник статический
echo "📦 Checking binary type..."
file websocket_server
ldd websocket_server 2>/dev/null || echo "Binary is static - no dependencies"

# Копируем необходимые файлы
cp websocket_server ../websocket_server_static
cp ../settings.json .

echo "✅ Static build completed: websocket_server_static"
echo "📊 Binary size: $(du -h websocket_server_static | cut -f1)"