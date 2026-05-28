#!/usr/bin/env bash
# ascii-kicker-2026 — auto-dependency installer
# Detects your OS and installs the required packages.
# Run: bash install_deps.sh

set -euo pipefail

RED='\033[0;31m'
GREEN='\033[0;32m'
YELLOW='\033[1;33m'
CYAN='\033[0;36m'
NC='\033[0m'

echo -e "${CYAN}"
echo "  ╔═══════════════════════════════════════════╗"
echo "  ║   ascii-kicker-2026 — dependency installer ║"
echo "  ╚═══════════════════════════════════════════╝"
echo -e "${NC}"

detect_os() {
    if [ "$(uname)" = "Darwin" ]; then
        echo "macos"
        return
    fi

    if [ "$(uname)" = "FreeBSD" ]; then
        echo "freebsd"
        return
    fi

    if [ -f /etc/os-release ]; then
        . /etc/os-release
        case "$ID" in
            debian|ubuntu|linuxmint|pop|elementary|zorin)
                echo "debian"
                ;;
            fedora|rhel|centos)
                echo "fedora"
                ;;
            arch|manjaro|endeavouros|artix)
                echo "arch"
                ;;
            opensuse*|suse)
                echo "suse"
                ;;
            alpine)
                echo "alpine"
                ;;
            void)
                echo "void"
                ;;
            gentoo)
                echo "gentoo"
                ;;
            nixos)
                echo "nixos"
                ;;
            *)
                echo "unknown"
                ;;
        esac
    elif [ -f /etc/arch-release ]; then
        echo "arch"
    elif [ -f /etc/debian_version ]; then
        echo "debian"
    elif [ -f /etc/fedora-release ]; then
        echo "fedora"
    elif [ -f /etc/alpine-release ]; then
        echo "alpine"
    else
        echo "unknown"
    fi
}

run_as_root() {
    if [ "$(id -u)" -eq 0 ]; then
        "$@"
    elif command -v sudo &>/dev/null; then
        sudo "$@"
    elif command -v doas &>/dev/null; then
        doas "$@"
    else
        echo -e "${RED}Need root privileges. Install manually or run as root.${NC}"
        exit 1
    fi
}

OS=$(detect_os)
echo -e "${YELLOW}Detected OS:${NC} ${OS}"

case "$OS" in
    debian)
        echo -e "${GREEN}>> Updating package lists...${NC}"
        run_as_root apt-get update -qq
        echo -e "${GREEN}>> Installing build tools and SDL2...${NC}"
        run_as_root apt-get install -y -qq \
            cmake \
            build-essential \
            pkg-config \
            libsdl2-dev \
            libsdl2-mixer-dev
        ;;

    fedora)
        echo -e "${GREEN}>> Installing build tools and SDL2...${NC}"
        run_as_root dnf install -y \
            cmake \
            gcc-c++ \
            pkgconfig \
            SDL2-devel \
            SDL2_mixer-devel
        ;;

    arch)
        echo -e "${GREEN}>> Installing build tools and SDL2...${NC}"
        run_as_root pacman -S --noconfirm \
            cmake \
            base-devel \
            pkg-config \
            sdl2 \
            sdl2_mixer
        ;;

    suse)
        echo -e "${GREEN}>> Installing build tools and SDL2...${NC}"
        run_as_root zypper install -y \
            cmake \
            gcc-c++ \
            pkg-config \
            libSDL2-devel \
            libSDL2_mixer-devel
        ;;

    alpine)
        echo -e "${GREEN}>> Installing build tools and SDL2...${NC}"
        run_as_root apk add \
            cmake \
            build-base \
            pkgconf \
            sdl2-dev \
            sdl2_mixer-dev
        ;;

    void)
        echo -e "${GREEN}>> Installing build tools and SDL2...${NC}"
        run_as_root xbps-install -Sy \
            cmake \
            base-devel \
            pkg-config \
            SDL2-devel \
            SDL2_mixer-devel
        ;;

    gentoo)
        echo -e "${GREEN}>> Installing build tools and SDL2...${NC}"
        run_as_root emerge --ask=n \
            dev-util/cmake \
            media-libs/libsdl2 \
            media-libs/sdl2-mixer
        ;;

    nixos)
        echo -e "${YELLOW}NixOS detected. Enter a nix-shell:${NC}"
        echo ""
        echo "  nix-shell -p cmake gcc SDL2 SDL2_mixer pkg-config"
        echo ""
        echo "Then run: ./build.sh"
        exit 0
        ;;

    macos)
        if ! command -v brew &>/dev/null; then
            echo -e "${YELLOW}Homebrew not found. Installing...${NC}"
            /bin/bash -c "$(curl -fsSL https://raw.githubusercontent.com/Homebrew/install/HEAD/install.sh)"
        fi
        echo -e "${GREEN}>> Installing build tools and SDL2...${NC}"
        brew install cmake sdl2 sdl2_mixer pkg-config
        ;;

    freebsd)
        echo -e "${GREEN}>> Installing build tools and SDL2...${NC}"
        run_as_root pkg install -y cmake pkgconf sdl2 sdl2_mixer
        ;;

    *)
        echo -e "${RED}Unsupported or unknown OS: $(uname -a)${NC}"
        echo ""
        echo "You'll need to install manually:"
        echo "  - C++17 compiler (gcc/clang)"
        echo "  - CMake >= 3.16"
        echo "  - SDL2 development libraries"
        echo "  - SDL2_mixer development libraries"
        echo ""
        echo "See README.md for platform-specific commands."
        exit 1
        ;;
esac

echo ""
echo -e "${GREEN}✅ Dependencies installed successfully!${NC}"
echo -e "${CYAN}   Now run:${NC}"
echo ""
echo "   ./build.sh run"
echo ""
