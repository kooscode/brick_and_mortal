// Brick & Mortal's ISO launcher: started from the folder that holds the game's disc image, it mounts the image as the
// DVD drive and starts the game from it, so D: is the image when the game runs.
//
// The BIOS's virtual disc device does the mounting (OXOS, and other BIOSes with the same device): the launcher opens
// \Device\CdRom1, asks it to mount the image as \Device\CdRom0, writes the kernel's launch data page for
// "\Device\CdRom0;default.xbe" and quick-reboots into it. Every call is a retail kernel export. A BIOS without the
// device, a folder without an image, or a failed mount is said on the screen, and the launcher waits there (the
// power button ends it).

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>
#include <xodk.hpp>

namespace {

// --- The kernel's interface (retail exports, stdcall; the structures as the kernel lays them out)

using NTSTATUS = long;
using HANDLE = void *;

struct AnsiString {
    uint16_t length;
    uint16_t maximumLength;
    char *buffer;
};

struct ObjectAttributes {
    HANDLE rootDirectory;
    AnsiString *objectName;
    uint32_t attributes;
};

struct IoStatusBlock {
    NTSTATUS status;
    uintptr_t information;
};

// The launch data page the kernel keeps across a quick reboot: what to start, and data for it.
struct LaunchDataPage {
    uint32_t launchDataType;
    uint32_t titleId;
    char launchPath[520];
    uint32_t flags;
    uint8_t pad[492];
    uint8_t launchData[3072];
};
static_assert(sizeof(LaunchDataPage) == 4096);

extern "C" {
NTSTATUS __stdcall NtOpenFile(HANDLE *file, uint32_t desiredAccess, ObjectAttributes *attributes, IoStatusBlock *status, uint32_t shareAccess,
                              uint32_t openOptions);
NTSTATUS __stdcall NtDeviceIoControlFile(HANDLE file, HANDLE event, void *apcRoutine, void *apcContext, IoStatusBlock *status, uint32_t code,
                                         void *input, uint32_t inputLength, void *output, uint32_t outputLength);
NTSTATUS __stdcall NtClose(HANDLE handle);
void __stdcall RtlInitAnsiString(AnsiString *destination, const char *source);
void *__stdcall MmAllocateContiguousMemory(uint32_t bytes);
void __stdcall MmPersistContiguousMemory(void *address, uint32_t bytes, uint32_t persist);
void __stdcall HalReturnToFirmware(uint32_t routine);
__declspec(dllimport) extern LaunchDataPage *LaunchDataPage;
__declspec(dllimport) extern AnsiString XeImageFileName;
}

constexpr uint32_t GENERIC_READ = 0x80000000;
constexpr uint32_t SYNCHRONIZE = 0x00100000;
constexpr uint32_t FILE_SHARE_READ = 0x00000001;
constexpr uint32_t FILE_SYNCHRONOUS_IO_NONALERT = 0x00000020;
constexpr uint32_t OBJ_CASE_INSENSITIVE = 0x00000040;
constexpr uint32_t LAUNCH_DATA_TITLE = 0;
constexpr uint32_t QUICK_REBOOT = 2;
// The title ID the launch carries: not the game's own, so the game never takes the launch for a return from its own
// relaunch (it starts with no launch data either way).
constexpr uint32_t NEUTRAL_TITLE_ID = 0xFFFF0002;

// --- The virtual disc device's mount request

constexpr uint32_t MOUNT_DISC = 0x1EE7CD01;
constexpr uint8_t PLAIN_IMAGE = 0;

struct MountRequest {
    uint8_t parts;
    uint8_t type;
    uint8_t pad[2];
    AnsiString path[8];
    AnsiString link;
};
static_assert(sizeof(MountRequest) == 0x4C);

// Says what went wrong on the screen and in the log, then waits there (the person goes back with the power button).
[[noreturn]] void Fail(const char *what)
{
    std::printf("brick_and_mortal_launcher: %s\n", what);
    if (xodk::graphics::video::SetMode(640, 480, 32, xodk::graphics::video::DEFAULT_REFRESH_HZ)) {
        xodk::debug::screen::SetTextColor(0xFF8060);
        xodk::debug::screen::Print("Brick & Mortal could not start from its disc image.\n\n");
        xodk::debug::screen::SetTextColor(0xFFFFFF);
        xodk::debug::screen::Print("%s\n", what);
    }
    for (;;)
        std::this_thread::sleep_for(std::chrono::seconds(1));
}

// The folder the launcher was started from, as a kernel path ("\Device\Harddisk0\Partition1\Games\Brick & Mortal\").
std::string OwnFolder()
{
    std::string image(XeImageFileName.buffer, XeImageFileName.length);
    size_t slash = image.find_last_of('\\');
    return slash == std::string::npos ? std::string() : image.substr(0, slash + 1);
}

// The disc image in the launcher's own folder (D: is that folder): the first .iso there.
std::string FindImage()
{
    std::vector<xodk::console::storage::DirectoryEntry> entries;
    xodk::console::storage::ListResult listed = xodk::console::storage::ListDirectory("D:\\", &entries);
    if (listed != xodk::console::storage::ListResult::SUCCESS)
        return {};
    for (const auto &entry : entries) {
        const std::string &name = entry.name;
        if (!entry.isDirectory && name.size() > 4 && (name.compare(name.size() - 4, 4, ".iso") == 0 || name.compare(name.size() - 4, 4, ".ISO") == 0))
            return name;
    }
    return {};
}

// Mounts the image at path as \Device\CdRom0 through the BIOS's virtual disc device.
void MountImage(const std::string &path)
{
    AnsiString deviceName;
    RtlInitAnsiString(&deviceName, "\\Device\\CdRom1");
    ObjectAttributes attributes{nullptr, &deviceName, OBJ_CASE_INSENSITIVE};
    IoStatusBlock status{};
    HANDLE device = nullptr;
    NTSTATUS opened = NtOpenFile(&device, GENERIC_READ | SYNCHRONIZE, &attributes, &status, FILE_SHARE_READ, FILE_SYNCHRONOUS_IO_NONALERT);
    if (opened < 0)
        Fail("This BIOS has no virtual disc drive (\\Device\\CdRom1), so it cannot mount disc images. OXOS has one.");
    MountRequest request{};
    request.parts = 1;
    request.type = PLAIN_IMAGE;
    RtlInitAnsiString(&request.path[0], path.c_str());
    RtlInitAnsiString(&request.link, "\\Device\\CdRom0");
    NTSTATUS mounted = NtDeviceIoControlFile(device, nullptr, nullptr, nullptr, &status, MOUNT_DISC, &request, sizeof(request), nullptr, 0);
    NtClose(device);
    if (mounted < 0) {
        char message[160];
        std::snprintf(message, sizeof(message), "The disc image could not be mounted (status 0x%08lX).", static_cast<unsigned long>(mounted));
        Fail(message);
    }
}

// Starts \Device\CdRom0\default.xbe: the launch data page says what, a quick reboot starts it.
[[noreturn]] void LaunchDisc()
{
    if (LaunchDataPage == nullptr) {
        LaunchDataPage = static_cast<struct LaunchDataPage *>(MmAllocateContiguousMemory(sizeof(struct LaunchDataPage)));
        if (LaunchDataPage == nullptr)
            Fail("No memory for the launch data page.");
    }
    MmPersistContiguousMemory(LaunchDataPage, sizeof(struct LaunchDataPage), 1);
    std::memset(LaunchDataPage, 0, sizeof(struct LaunchDataPage));
    LaunchDataPage->launchDataType = LAUNCH_DATA_TITLE;
    LaunchDataPage->titleId = NEUTRAL_TITLE_ID;
    std::snprintf(LaunchDataPage->launchPath, sizeof(LaunchDataPage->launchPath), "\\Device\\CdRom0;default.xbe");
    HalReturnToFirmware(QUICK_REBOOT);
    for (;;)
        std::this_thread::sleep_for(std::chrono::seconds(1));
}

}  // namespace

int main()
{
    std::string folder = OwnFolder();
    std::string image = FindImage();
    if (folder.empty() || image.empty())
        Fail("No .iso disc image beside the launcher. Keep the launcher (default.xbe) and the game's .iso in one folder.");
    std::printf("brick_and_mortal_launcher: mounting %s%s\n", folder.c_str(), image.c_str());
    MountImage(folder + image);
    LaunchDisc();
}
