class Detoprox < Formula
  desc "Compilador declarativo spec-to-system (.dpx -> API REST, SQLite, Web UI y Studio)"
  homepage "https://github.com/juniorvaleraofficial/Detoprox"
  version "1.2.0"
  license "MIT"

  on_macos do
    url "https://github.com/juniorvaleraofficial/Detoprox/releases/download/v1.2.0/dpx-v1.2.0-macOS-arm64.tar.gz"
    sha256 "0b7b5167ed75914e57352f76f3948e83695a2948f7933f589601c218b381f855"
  end

  on_linux do
    url "https://github.com/juniorvaleraofficial/Detoprox/releases/download/v1.2.0/dpx-v1.2.0-Linux-x86_64.tar.gz"
    sha256 "f1c2818f6592260779e952d09b3458a4e2e3e951b1236bd4113c84a0b80f2b20"
  end

  def install
    bin.install "dpx"
    pkgshare.install "examples" if Dir.exist?("examples")
  end

  test do
    assert_match "dpx 1.2.0", shell_output("#{bin}/dpx version")
  end
end
