class Detoprox < Formula
  desc "Compilador declarativo spec-to-system (.dpx -> API REST, SQLite, Web UI y Studio)"
  homepage "https://github.com/juniorvaleraofficial/Detoprox"
  version "1.3.0"
  license "MIT"

  on_macos do
    url "https://github.com/juniorvaleraofficial/Detoprox/releases/download/v1.3.0/dpx-v1.3.0-macOS-arm64.tar.gz"
    sha256 "b4be91731205321e52446356ff4f6385f5b5d48da30be7ceab43f027a149ed0a"
  end

  on_linux do
    url "https://github.com/juniorvaleraofficial/Detoprox/releases/download/v1.3.0/dpx-v1.3.0-Linux-x86_64.tar.gz"
    sha256 "6ce774c8b9f10a51b1c6d420d99559bafd63748e6d925e7a93df01b51a39ede3"
  end

  def install
    bin.install "dpx"
    pkgshare.install "examples" if Dir.exist?("examples")
  end

  test do
    assert_match "dpx 1.3.0", shell_output("#{bin}/dpx version")
  end
end
