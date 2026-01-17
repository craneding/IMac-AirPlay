#!/bin/bash
# 在 macOS 12+ 上安装 UxPlay (开源 AirPlay 接收器)
#
# 使用方法：
#   chmod +x install_uxplay.sh
#   ./install_uxplay.sh

set -e

echo "🚀 UxPlay 安装脚本 (macOS)"
echo "=========================="
echo ""

# 检查 Homebrew
if ! command -v brew &> /dev/null; then
    echo "❌ 需要先安装 Homebrew"
    echo "   运行: /bin/bash -c \"\$(curl -fsSL https://raw.githubusercontent.com/Homebrew/install/HEAD/install.sh)\""
    exit 1
fi

# 安装依赖
echo "📦 安装依赖..."
brew install cmake pkg-config openssl@3 libplist gstreamer

# 创建临时目录
TEMP_DIR=$(mktemp -d)
cd "$TEMP_DIR"

echo ""
echo "📥 下载 UxPlay 源码..."
git clone https://github.com/FDH2/UxPlay.git
cd UxPlay

echo ""
echo "🔧 配置..."
mkdir -p build
cd build

# 配置 CMake (设置 OpenSSL 路径)
cmake .. \
    -DOPENSSL_ROOT_DIR=/usr/local/opt/openssl@3 \
    -DCMAKE_BUILD_TYPE=Release

echo ""
echo "🔨 编译..."
make -j$(sysctl -n hw.ncpu)

echo ""
echo "📥 安装..."
sudo make install

echo ""
echo "🧹 清理临时文件..."
cd /
rm -rf "$TEMP_DIR"

echo ""
echo "✅ UxPlay 安装完成！"
echo ""
echo "🚀 使用方法："
echo "   uxplay                    # 使用默认设置启动"
echo "   uxplay -n \"My iMac\"       # 自定义名称"
echo "   uxplay -s 1920x1080       # 指定分辨率"
echo "   uxplay -fps 60            # 60fps"
echo ""
echo "📱 在 iPhone/iPad 控制中心选择屏幕镜像即可连接"
