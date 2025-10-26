../RS_Gateway/docker/dockcross bash -lc '
  set -e
  SRC=/work
  BUILD=$SRC/build-arm

  # Пересобрать только изменённые файлы
  cmake --build "$BUILD" -j
'