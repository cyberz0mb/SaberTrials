// Keep a recovery copy until the shell confirms that the item actually entered the bin.
#include <shobjidl.h>
#pragma comment(lib,"shell32.lib")
#pragma comment(lib,"ole32.lib")
#pragma comment(lib,"uuid.lib")
namespace stdlc {
class BinReceipt final : public IFileOperationProgressSink {
    LONG refs = 1;
public:
    bool recycled = false;
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** p) override {
        if (!p) return E_POINTER;
        *p = nullptr;
        if (id != IID_IUnknown && id != IID_IFileOperationProgressSink) return E_NOINTERFACE;
        *p = static_cast<IFileOperationProgressSink*>(this); AddRef(); return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&refs); }
    ULONG STDMETHODCALLTYPE Release() override { return InterlockedDecrement(&refs); }
    HRESULT STDMETHODCALLTYPE StartOperations() override {return S_OK;}
    HRESULT STDMETHODCALLTYPE FinishOperations(HRESULT) override {return S_OK;}
    HRESULT STDMETHODCALLTYPE PreDeleteItem(DWORD flags, IShellItem*) override {
        return (flags & TSF_DELETE_RECYCLE_IF_POSSIBLE) ? S_OK : E_ABORT;
    }
    HRESULT STDMETHODCALLTYPE PostDeleteItem(DWORD, IShellItem*, HRESULT result, IShellItem* inBin) override {
        recycled = SUCCEEDED(result) && inBin; return S_OK;
    }
    HRESULT STDMETHODCALLTYPE PreRenameItem(DWORD, IShellItem*, LPCWSTR) override {return S_OK;}
    HRESULT STDMETHODCALLTYPE PostRenameItem(DWORD, IShellItem*, LPCWSTR, HRESULT, IShellItem*) override {return S_OK;}
    HRESULT STDMETHODCALLTYPE PreMoveItem(DWORD, IShellItem*, IShellItem*, LPCWSTR) override {return S_OK;}
    HRESULT STDMETHODCALLTYPE PostMoveItem(DWORD, IShellItem*, IShellItem*, LPCWSTR, HRESULT, IShellItem*) override {return S_OK;}
    HRESULT STDMETHODCALLTYPE PreCopyItem(DWORD, IShellItem*, IShellItem*, LPCWSTR) override {return S_OK;}
    HRESULT STDMETHODCALLTYPE PostCopyItem(DWORD, IShellItem*, IShellItem*, LPCWSTR, HRESULT, IShellItem*) override {return S_OK;}
    HRESULT STDMETHODCALLTYPE PreNewItem(DWORD, IShellItem*, LPCWSTR) override {return S_OK;}
    HRESULT STDMETHODCALLTYPE PostNewItem(DWORD, IShellItem*, LPCWSTR, LPCWSTR, DWORD, HRESULT, IShellItem*) override {return S_OK;}
    HRESULT STDMETHODCALLTYPE UpdateProgress(UINT, UINT) override {return S_OK;}
    HRESULT STDMETHODCALLTYPE ResetTimer() override {return S_OK;}
    HRESULT STDMETHODCALLTYPE PauseTimer() override {return S_OK;}
    HRESULT STDMETHODCALLTYPE ResumeTimer() override {return S_OK;}
};
static bool recycleFile(const std::wstring& path, std::string& message) {
    auto backup = path + L".recycle-recovery";
    if (!CreateHardLinkW(backup.c_str(),path.c_str(),nullptr) && !CopyFileW(path.c_str(),backup.c_str(),TRUE)) {
        message="Could not create a recovery copy. The package is still in place."; return false;
    }
    HRESULT init=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    IFileOperation* op=nullptr; IShellItem* item=nullptr; BinReceipt receipt;
    HRESULT hr=CoCreateInstance(CLSID_FileOperation,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&op));
    if (SUCCEEDED(hr)) hr=SHCreateItemFromParsingName(path.c_str(),nullptr,IID_PPV_ARGS(&item));
    if (SUCCEEDED(hr)) hr=op->SetOperationFlags(FOFX_RECYCLEONDELETE|FOF_ALLOWUNDO|FOF_NO_UI);
    if (SUCCEEDED(hr)) hr=op->DeleteItem(item,&receipt);
    if (SUCCEEDED(hr)) hr=op->PerformOperations();
    if (item) item->Release();
    if (op) op->Release();
    if (SUCCEEDED(init)) CoUninitialize();
    if (receipt.recycled) {
        if (!DeleteFileW(backup.c_str())) message="Recycled. A .recycle-recovery copy remains beside the original location.";
        else message="Sent to the Windows Recycle Bin.";
        return true;
    }
    if (GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES && !MoveFileW(backup.c_str(),path.c_str())) {
        message="Windows could not recycle or restore it. Your file is preserved with the .recycle-recovery suffix."; return false;
    }
    DeleteFileW(backup.c_str());
    message="The Recycle Bin is unavailable here. Your package was kept."; return false;
}
}
