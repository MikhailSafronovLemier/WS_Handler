#!/bin/bash
set -euo pipefail

REPO_URL="https://github.com/MikhailSafronovLemier/WS_Handler.git"
BRANCH="main"

usage() {
  echo "Usage:"
  echo "  $0                # обычная синхронизация (только код)"
  echo "  $0 --clean-history # однократная полная очистка истории и форс-пуш"
}

if [ "${1:-}" = "-h" ] || [ "${1:-}" = "--help" ]; then
  usage
  exit 0
fi

if [ "$(id -u)" -eq 0 ]; then
  echo "❌ Не запускай с sudo: коммиты будут от root."
  exit 1
fi

echo "=== 🧩 Пишу строгий .gitignore (whitelist) ==="
# Игнорируем всё, кроме исходников, CMake и скриптов.
cat > .gitignore <<'EOF'
# --- по умолчанию игнорируем всё ---
/*

# --- Разрешённый список (код и сборочная конфигурация) ---
!.gitignore
!README*
!LICENSE*
!CMakeLists.txt
!CMakePresets.json
!cmake/
!include/
!src/
!*.sh

# Явно разрешим твои скрипты
!start_server.sh
!CrossCmpile.sh
!build_static.sh
!sync_code_only.sh
!sync_to_git.sh

# Если есть свои конфиги, добавляй сюда, либо раскомментируй:
# !settings.json

# --- third_party: только исходники и файлы сборки, без архивов/бинарей ---
!third_party/
third_party/**
!third_party/**/*.h
!third_party/**/*.hpp
!third_party/**/*.c
!third_party/**/*.cc
!third_party/**/*.cpp
!third_party/**/CMakeLists.txt
!third_party/**/*.cmake
!third_party/**/LICENSE*
!third_party/**/README*

# --- Явные исключения крупных/лишних артефактов ---
# build/ и прочие сборочные директории
build/
build-arm/
build_static/
cmake-build-*/

# архива/пакеты/образы
*.zip
*.tar
*.tar.*
*.gz
*.7z
*.bz2
*.xz
*.deb
*.iso

# промежуточные/бинарники
*.o
*.so
*.a
*.exe
*.out
*.log

# CMake промежуточные
CMakeFiles/
CMakeCache.txt
*.cmake
Makefile
compile_commands.json
*.ninja
.ninja_deps
.ninja_log

# IDE/OS
.vscode/
.idea/
.DS_Store
Thumbs.db

# конкретные каталоги/артефакты из твоего дерева
archiveWS/
archiveWS.zip
websocket_server_static/
mainBackup
.toolchains/
EOF

echo "=== 🧠 Git init/remote ==="
[ -d .git ] || git init

if ! git remote get-url origin >/dev/null 2>&1; then
  git remote add origin "$REPO_URL"
fi

# имя/почта (локально) если не заданы
git config user.name  >/dev/null 2>&1 || git config user.name  "${USER}"
git config user.email >/dev/null 2>&1 || git config user.email "${USER}@localhost"

# Функция: обычная синхронизация (без переписывания истории)
normal_sync() {
  echo "=== 📦 Пересобираю индекс под whitelist ==="
  git rm -rf --cached . >/dev/null 2>&1 || true
  git add .

  if git diff --cached --quiet; then
    echo "ℹ️ Нет изменений для коммита."
  else
    git commit -m "Sync: code-only $(date '+%Y-%m-%d %H:%M:%S')"
  fi

  # гарантируем ветку $BRANCH
  if ! git rev-parse --verify "$BRANCH" >/dev/null 2>&1; then
    git checkout -b "$BRANCH"
  else
    git checkout "$BRANCH"
  fi

  echo "=== 🚀 Пуш ==="
  git push -u origin "$BRANCH"
  echo "✅ Готово (обычная синхронизация)."
}

# Функция: чистая история (орфанная ветка) + форс-пуш
clean_history() {
  echo "=== 🧨 Переписываю историю (orphan) — code-only ==="
  # создаём новую ветку без родителей
  git checkout --orphan clean-main
  git rm -rf --cached . >/dev/null 2>&1 || true
  git add .
  git commit -m "Initial clean commit: code-only $(date '+%Y-%m-%d %H:%M:%S')"

  # заменить main новой веткой
  git branch -D "$BRANCH" >/dev/null 2>&1 || true
  git branch -M clean-main "$BRANCH"

  echo "=== 🚀 Форс-пуш в $BRANCH (переписанная история) ==="
  git push -u origin "$BRANCH" --force
  echo "✅ Готово (история очищена и переписана)."
}

if [ "${1:-}" = "--clean-history" ]; then
  clean_history
else
  normal_sync
fi
