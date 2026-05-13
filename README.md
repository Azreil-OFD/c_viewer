# c_viewer — Полная инструкция по запуску

## Платформы

| | Arch Linux | Raspberry Pi Zero 2 W |
|---|---|---|
| **Роль** | Разработка / тест | Production (kiosk) |
| **Arch** | x86_64 | ARM64 (aarch64) |
| **RAM** | любой | ~500 MB |
| **Display** | Wayland (sway) или X11 | Wayland + **Cage** |
| **HW decode** | VAAPI / NVDEC | V4L2 (VideoCore IV) |

---

# ЧАСТЬ 1 — Arch Linux (разработка)

## 1.1 Зависимости

```bash
# Основные инструменты сборки
sudo pacman -S --noconfirm \
    base-devel cmake git pkg-config

# SDL2
sudo pacman -S --noconfirm \
    sdl2 sdl2_image

# libmpv
sudo pacman -S --noconfirm \
    mpv

# (libmpv входит в пакет mpv, заголовки — в mpv тоже)
# Проверить что dev-заголовки есть:
ls /usr/include/mpv/client.h
```

> **Arch особенность:** пакет `mpv` уже включает `libmpv.so` и заголовки.  
> Отдельного `libmpv-dev` нет, всё в одном пакете.

## 1.2 Опциональный Wayland kiosk на Arch (Cage)

Если хочешь протестировать kiosk-режим локально:

```bash
# Установить Cage из AUR
yay -S cage
# или через paru:
paru -S cage

# Или собрать вручную:
sudo pacman -S meson wayland-protocols wlroots
git clone https://github.com/cage-kiosk/cage.git
cd cage && meson setup build && ninja -C build && sudo ninja -C build install
```

## 1.3 Сборка проекта

```bash
git clone <your-repo-url> c_viewer
cd c_viewer

# Создать структуру
mkdir -p media
# скопировать тестовые видео в media/
# скопировать qr.png в корень

# Сборка
cmake -B build -DCMAKE_BUILD_TYPE=Debug   # Debug для разработки
cmake --build build -j$(nproc)

# Запуск (на Arch — обычный запуск, Wayland или X11)
cd ~/c_viewer
./build/c_viewer

# Запуск в kiosk-режиме через Cage (нужна активная TTY сессия, не SSH):
cage -- ./build/c_viewer
```

## 1.4 Перекодирование видео (на Arch)

```bash
# Установить ffmpeg если нет
sudo pacman -S ffmpeg

# Запустить транскодер
cd ~/c_viewer
./transcode.sh

# Dry-run (посмотреть без изменений)
./transcode.sh --dry-run
```

## 1.5 HW-ускорение на Arch (опционально, для теста)

```bash
# Intel GPU — VAAPI
sudo pacman -S intel-media-driver libva-utils
vainfo  # проверить что работает

# NVIDIA — NVDEC (проприетарный драйвер)
# В main.cpp уже стоит hwdec=auto — автоопределение

# Проверить что mpv использует HW:
mpv --hwdec=auto --vo=gpu media/video.mp4
```

---

# ЧАСТЬ 2 — Raspberry Pi Zero 2 W (production kiosk)

## 2.1 Выбор и запись ОС

**Используй: Raspberry Pi OS Lite (64-bit) — Bookworm**

```
Скачать: https://www.raspberrypi.com/software/operating-systems/
Версия: Raspberry Pi OS Lite (64-bit)
```

### Запись через Raspberry Pi Imager

1. Нажать **"Edit Settings"** перед записью
2. Установить:
   - Hostname: `kiosk` (или любой)
   - Логин/пароль: `pi` / `<твой пароль>`
   - Wi-Fi SSID и пароль
   - Включить SSH ✓
3. Записать на SD карту

---

## 2.2 Первое подключение и обновление

```bash
# Найти IP RPi в сети
nmap -sn 192.168.1.0/24 | grep -i raspberry
# или через роутер

# Подключиться по SSH
ssh pi@<IP>

# Полное обновление системы (займёт ~10 минут)
sudo apt update && sudo apt full-upgrade -y
sudo reboot
```

---

## 2.3 Настройка дисплея и GPU

### Редактировать /boot/firmware/config.txt

```bash
sudo nano /boot/firmware/config.txt
```

Привести к виду (или добавить):

```ini
# ── Видео и GPU ──────────────────────────────────────────────────────────────
# KMS/DRM драйвер — ОБЯЗАТЕЛЕН для Wayland/Cage
dtoverlay=vc4-kms-v3d

# GPU память (128 MB — достаточно для 1080p видео)
gpu_mem=128

# ── HDMI ─────────────────────────────────────────────────────────────────────
# Принудительно включить HDMI (даже если монитор не подключён при старте)
hdmi_force_hotplug=1

# Убрать чёрные полосы по краям (overscan)
disable_overscan=1

# Форсировать нормальный HDMI режим (не DVI)
hdmi_drive=2

# Опционально: задать разрешение явно
# Раскомментировать если монитор не определяет правильное разрешение:
# hdmi_group=2
# hdmi_mode=82    # 1920x1080 @ 60Hz
# hdmi_mode=85    # 1280x720 @ 60Hz

# ── Производительность ────────────────────────────────────────────────────────
# Включить 64-bit режим (уже включён в 64-bit OS, но для уверенности)
arm_64bit=1

# Отключить Bluetooth (если не нужен — экономия CPU/RAM)
dtoverlay=disable-bt

# ── Аудио ────────────────────────────────────────────────────────────────────
# Аудио через HDMI (если нужно)
# hdmi_drive=2  # уже выше
```

```bash
# Применить
sudo reboot
```

### Проверить что DRM/KMS работает

```bash
# После ребута:
ls /dev/dri/
# Должно быть: card0 (и возможно renderD128)

lsmod | grep vc4
# Должен быть загружен модуль vc4
```

---

## 2.4 Установка Cage (kiosk Wayland compositor)

```bash
sudo apt install -y cage
# Проверить версию
cage --version
```

### Что такое Cage

**Cage** — минималистичный Wayland compositor специально для kiosk-режима:
- Запускает **одно приложение** на весь экран
- Нет рабочего стола, нет панелей, нет taskbar
- Потребляет < 10 MB RAM
- Когда приложение закрывается — Cage тоже завершается
- Идеально для RPi kiosk

```
                 ┌─────────────────────────┐
                 │         Cage            │  ← Wayland compositor
                 │  ┌───────────────────┐  │
                 │  │    c_viewer       │  │  ← наше приложение
                 │  │  [video fullscreen]│  │
                 │  │  [QR в углу]      │  │
                 │  └───────────────────┘  │
                 └─────────────────────────┘
```

---

## 2.5 Установка зависимостей для сборки

```bash
sudo apt install -y \
    git cmake build-essential pkg-config \
    libmpv-dev \
    libsdl2-dev libsdl2-image-dev \
    libdrm-dev libegl1-mesa-dev libgles2-mesa-dev

# ffmpeg для транскодирования (запустить на своей машине или здесь)
sudo apt install -y ffmpeg

# Проверить что libmpv найден
pkg-config --modversion mpv
```

---

## 2.6 Копирование проекта на RPi

### Вариант A — через scp (с Arch/PC)

```bash
# На своей машине (Arch):
cd ~
scp -r c_viewer/ pi@<RPi-IP>:~/c_viewer
```

### Вариант B — через git

```bash
# На RPi:
git clone <your-repo-url> ~/c_viewer
```

### Добавить медиафайлы и QR

```bash
# С Arch на RPi:
scp media/*.mp4 pi@<RPi-IP>:~/c_viewer/media/
scp qr.png pi@<RPi-IP>:~/c_viewer/

# Или через USB накопитель:
# sudo mount /dev/sda1 /mnt
# cp /mnt/media/*.mp4 ~/c_viewer/media/
```

---

## 2.7 Перекодирование видео (рекомендуется делать на Arch)

RPi Zero 2 W имеет слабый CPU, перекодирование займёт очень долго.  
**Рекомендуется перекодировать на PC (Arch) и потом копировать готовые файлы.**

```bash
# На Arch:
cd ~/c_viewer
./transcode.sh --res 720   # 720p максимум для RPi Zero 2 W

# Копировать только перекодированные (суффикс _rpi) на RPi:
scp media/*_rpi.mp4 pi@<RPi-IP>:~/c_viewer/media/
```

---

## 2.8 Сборка на RPi

```bash
# SSH на RPi
ssh pi@<RPi-IP>

cd ~/c_viewer

# Release сборка (оптимизированная)
cmake -B build \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_CXX_FLAGS="-march=armv8-a+crc -mtune=cortex-a53"

# Сборка (4 ядра на Zero 2 W)
cmake --build build -j4

# Проверить что собралось
ls -lh build/c_viewer
```

---

## 2.9 Тест запуска (вручную)

**Важно:** запускать из корня проекта, чтобы найти `./media` и `./qr.png`.

```bash
# На RPi, из TTY (не SSH без активного дисплея):
cd ~/c_viewer
cage -- ./build/c_viewer

# Если запускаешь по SSH с активным дисплеем — нужны переменные:
export XDG_RUNTIME_DIR=/run/user/$(id -u)
cd ~/c_viewer
cage -- ./build/c_viewer
```

---

## 2.10 Автологин в TTY

Чтобы RPi автоматически входил под пользователем `pi` при старте:

```bash
sudo raspi-config
```

Навигация:
```
1 System Options
  → S5 Boot / Auto Login
    → B2 Console Autologin   ← выбрать это
```

Или вручную через systemd:

```bash
sudo mkdir -p /etc/systemd/system/getty@tty1.service.d/
sudo tee /etc/systemd/system/getty@tty1.service.d/autologin.conf << 'EOF'
[Service]
ExecStart=
ExecStart=-/sbin/agetty --autologin pi --noclear %I $TERM
EOF
sudo systemctl daemon-reload
```

---

## 2.11 Автозапуск c_viewer через systemd

### Создать unit-файл

```bash
sudo tee /etc/systemd/system/c_viewer.service << 'EOF'
[Unit]
Description=c_viewer Kiosk Player
Documentation=https://github.com/yourname/c_viewer
After=systemd-user-sessions.service local-fs.target
Wants=local-fs.target

[Service]
Type=simple
User=pi
Group=pi

# Рабочая директория — корень проекта (нужна для поиска ./media и ./qr.png)
WorkingDirectory=/home/pi/c_viewer

# Cage запускает c_viewer как единственное kiosk-приложение на Wayland
ExecStart=/usr/bin/cage -- /home/pi/c_viewer/build/c_viewer

# Перезапуск при падении (например отключение монитора)
Restart=always
RestartSec=5

# Задержка перед стартом (дать время DRM/KMS инициализироваться)
ExecStartPre=/bin/sleep 2

# Переменные окружения Wayland
Environment=XDG_RUNTIME_DIR=/run/user/1000
Environment=WLR_BACKENDS=drm
Environment=WLR_DRM_DEVICES=/dev/dri/card0

# Логи
StandardOutput=journal
StandardError=journal
SyslogIdentifier=c_viewer

[Install]
WantedBy=multi-user.target
EOF
```

### Включить и запустить

```bash
sudo systemctl daemon-reload
sudo systemctl enable c_viewer.service
sudo systemctl start c_viewer.service

# Проверить статус
sudo systemctl status c_viewer.service

# Следить за логами в реальном времени
journalctl -u c_viewer.service -f

# Посмотреть последние 50 строк лога
journalctl -u c_viewer.service -n 50
```

### Управление сервисом

```bash
# Остановить
sudo systemctl stop c_viewer.service

# Перезапустить (например после обновления видео)
sudo systemctl restart c_viewer.service

# Выключить автозапуск
sudo systemctl disable c_viewer.service
```

---

## 2.12 Обновление медиафайлов без перезапуска системы

```bash
# Скопировать новые файлы по SSH
scp new_video_rpi.mp4 pi@<RPi-IP>:~/c_viewer/media/

# Перезапустить плеер
ssh pi@<RPi-IP> "sudo systemctl restart c_viewer.service"
```

---

# Итоговая схема процесса

```
[Arch Linux]                          [RPi Zero 2 W]
    │                                       │
    ├─ Разработка/редактирование кода       │
    ├─ Транскодирование видео               │
    │  ./transcode.sh --res 720             │
    │                                       │
    ├─ Копирование на RPi ─────────────────►├─ ~/c_viewer/media/*_rpi.mp4
    │  scp media/*_rpi.mp4 pi@rpi:...      ├─ ~/c_viewer/qr.png
    │  scp qr.png pi@rpi:...               │
    │                                       ├─ cmake + make (j4)
    │                                       ├─ systemd autostart
    │                                       └─ Cage → c_viewer (kiosk)
```

---

# Troubleshooting

## ❌ `Cannot open display` / `cage: no DRM device found`

```bash
# Проверить DRM устройства
ls /dev/dri/

# Если /dev/dri/ пустой — vc4-kms-v3d не загружен
cat /boot/firmware/config.txt | grep vc4
# Должно быть: dtoverlay=vc4-kms-v3d

# Проверить модуль
lsmod | grep vc4
dmesg | grep vc4
```

## ❌ Видео тормозит / CPU 100%

```bash
# Проверить что HW декодирование работает:
mpv --hwdec=auto --vo=gpu media/test_rpi.mp4

# Если не работает — принудительно указать в main.cpp:
# mpv_set_option_string(mpv, "hwdec", "v4l2m2m-copy");

# Убедиться что видео в H.264 (не H.265/HEVC — нет HW поддержки):
ffprobe media/video.mp4 2>&1 | grep "Video:"
```

## ❌ Нет звука через HDMI

```bash
# В /boot/firmware/config.txt добавить:
hdmi_drive=2

# Установить вывод звука:
# Или убрать audio из main.cpp — нет строки 'audio-display=no'
```

## ❌ Чёрный экран / отображается не на той карте

```bash
# Список DRM карт
ls /dev/dri/
# Указать конкретную карту в сервисе:
Environment=WLR_DRM_DEVICES=/dev/dri/card1   # попробовать card1
```

## ❌ `pkg-config: mpv not found` при сборке

```bash
# Arch:
sudo pacman -S mpv

# RPi:
sudo apt install libmpv-dev
pkg-config --libs mpv   # должно вернуть -lmpv
```

## ❌ QR не отображается

```bash
# Убедиться что файл на месте и запуск из правильной директории:
cd ~/c_viewer
ls qr.png            # должен быть здесь
./build/c_viewer     # запускать из корня проекта!
```

---

# Быстрый чеклист (RPi)

- [ ] RPi OS Lite 64-bit записан
- [ ] SSH включён, Wi-Fi настроен
- [ ] `sudo apt full-upgrade -y` выполнен
- [ ] `dtoverlay=vc4-kms-v3d` в config.txt
- [ ] `gpu_mem=128` в config.txt
- [ ] Зависимости установлены (`libmpv-dev sdl2 sdl2_image cage`)
- [ ] `ls /dev/dri/` показывает `card0`
- [ ] Видео перекодированы на PC (H.264 720p)
- [ ] `media/` и `qr.png` скопированы
- [ ] Сборка: `cmake -B build && cmake --build build -j4`
- [ ] Тест: `cage -- ./build/c_viewer` работает
- [ ] Автологин TTY настроен
- [ ] `c_viewer.service` создан и включён
- [ ] `sudo systemctl status c_viewer.service` → Active: active (running)
