#include "file_dialog.hpp"
#include "sv/vault.hpp"
#include <windows.h>

#include <shlobj.h>
#include <wrl/client.h>

namespace sv {
namespace {
using Microsoft::WRL::ComPtr;

void check_dialog(HRESULT result) {
    if (FAILED(result))
        throw Error(Errc::io,"无法使用文件选择窗口，系统错误码 " +
                             std::to_string(static_cast<unsigned long>(result)));
}

// 对话框使用 Windows Shell 的 COM 接口，所有返回路径都使用宽字符。
struct Apartment {
    Apartment() { check_dialog(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE)); }
    ~Apartment() { CoUninitialize(); }
};

std::optional<fs::path> show_dialog(HWND owner, const wchar_t* title, const wchar_t* button,
                                    const fs::path& suggested = {}, bool folder = false, std::vector<fs::path>* many=nullptr) {

    Apartment apartment;
    const bool save = !suggested.empty();
    ComPtr<IFileDialog> dialog;
    check_dialog(CoCreateInstance(save ? CLSID_FileSaveDialog : CLSID_FileOpenDialog,
                                  nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&dialog)));
    FILEOPENDIALOGOPTIONS options{};
    check_dialog(dialog->GetOptions(&options));
    // 不改变相对路径的基准，不向“最近使用”添加文件，也不试写导出目标。
    options |= FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR | FOS_PATHMUSTEXIST | FOS_DONTADDTORECENT;
    if (many) options |= FOS_ALLOWMULTISELECT;
    if (folder) {
        options |= FOS_PICKFOLDERS;
    } else if (save) {
        // 核心层始终拒绝覆盖，因此不向用户提供“替换”选项。
        options &= ~FOS_OVERWRITEPROMPT;
        options |= FOS_NOTESTFILECREATE;
    } else {
        options |= FOS_FILEMUSTEXIST;
    }
    check_dialog(dialog->SetOptions(options));
    const COMDLG_FILTERSPEC types[] = {{L"所有文件", L"*.*"}};
    if (!folder) check_dialog(dialog->SetFileTypes(1,types));
    check_dialog(dialog->SetTitle(title));
    check_dialog(dialog->SetOkButtonLabel(button));
    if (save) check_dialog(dialog->SetFileName(suggested.c_str()));

    if (!owner) owner = GetConsoleWindow();
    HRESULT result = dialog->Show(IsWindowVisible(owner) ? owner : nullptr);
    if (result == HRESULT_FROM_WIN32(ERROR_CANCELLED)) return std::nullopt;
    check_dialog(result);

    if (many) {
        ComPtr<IFileOpenDialog> open;
        check_dialog(dialog.As(&open));
        ComPtr<IShellItemArray> items;
        check_dialog(open->GetResults(&items));
        DWORD count=0;
        check_dialog(items->GetCount(&count));
        for (DWORD i=0;i<count;++i) {
            ComPtr<IShellItem> file;
            check_dialog(items->GetItemAt(i,&file));
            PWSTR p=nullptr;
            check_dialog(file->GetDisplayName(SIGDN_FILESYSPATH,&p));
            std::unique_ptr<wchar_t,decltype(&CoTaskMemFree)> value(p,CoTaskMemFree);
            many->emplace_back(value.get());
        }
        return std::nullopt;
    }
    ComPtr<IShellItem> item;
    check_dialog(dialog->GetResult(&item));
    PWSTR raw = nullptr;
    check_dialog(item->GetDisplayName(SIGDN_FILESYSPATH,&raw));
    std::unique_ptr<wchar_t,decltype(&CoTaskMemFree)> name(raw,CoTaskMemFree);
    return fs::path(name.get());
}
}

std::vector<fs::path> select_many(HWND owner) {
    std::vector<fs::path> files;
    show_dialog(owner,L"选择要导入的文件",L"导入",{},false,&files);
    return files;
}
std::optional<fs::path> pick_directory(HWND owner,const wchar_t* title) {
    return show_dialog(owner,title,L"选择文件夹",{},true);
}
std::optional<fs::path> select_file(const fs::path& suggested, HWND owner) {
    if (suggested.empty()) return show_dialog(owner,L"选择要导入的文件",L"导入");
    return show_dialog(owner,L"导出明文文件",L"保存",suggested);
}

std::optional<fs::path> select_folder(bool create, HWND owner) {
    return show_dialog(owner,create ? L"选择新保险箱的存放位置" : L"打开已有保险箱",
                       create ? L"选择位置" : L"打开保险箱",{},true);
}
}
