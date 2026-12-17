#include <windows.h>
#include <d3d12.h>
#include <wrl.h>
#include <memory>
#include <new>
#include <MinHook.h>
#include "TargetFunctionHook.h"
#include "UAL/UnityLog.h"

extern "C" const size_t RasterSlotCreatePipelineLibrary;

namespace
{
using namespace Microsoft::WRL;
using Create = HRESULT(STDMETHODCALLTYPE*)(ID3D12Device1*, const void*, SIZE_T, REFIID, void**);
constexpr GUID storageId{0x9a1b9621, 0x4359, 0x40c9, {0x9d, 0xce, 0xe3, 0xa1, 0x81, 0x37, 0x3a, 0xee}};

struct Storage final : RuntimeClass<RuntimeClassFlags<ClassicCom>, IUnknown>
{
    explicit Storage(SIZE_T size) : bytes(new (std::nothrow) BYTE[size]) {}
    std::unique_ptr<BYTE[]> bytes;
};

HRESULT STDMETHODCALLTYPE CreateLibrary(Create original, ID3D12Device1* device, const void* source,
    SIZE_T size, REFIID iid, void** result)
{
    if (!source || !size || !result || (iid != __uuidof(ID3D12PipelineLibrary) && iid != __uuidof(ID3D12PipelineLibrary1)))
        return original(device, source, size, iid, result);

    // D3D12 borrows the input, including during Serialize at graphics device teardown.
    *result = nullptr;
    auto storage = Make<Storage>(size);
    if (!storage || !storage->bytes) return E_OUTOFMEMORY;
    memcpy(storage->bytes.get(), source, size);

    HRESULT hr = original(device, storage->bytes.get(), size, iid, result);
    if (FAILED(hr) || !*result) return hr;
    auto library = static_cast<ID3D12PipelineLibrary*>(*result);
    hr = library->SetPrivateDataInterface(storageId, storage.Get());
    if (FAILED(hr))
    {
        library->Release();
        *result = nullptr;
    }
    return hr;
}
}

void InstallPipelineLibraryLifetime(ID3D12Device* device)
{
    Microsoft::WRL::ComPtr<ID3D12Device1> device1;
    if (FAILED(device->QueryInterface(IID_PPV_ARGS(&device1)))) return;
    auto target = (*reinterpret_cast<void***>(device1.Get()))[RasterSlotCreatePipelineLibrary];
    auto status = TargetFunctionHook<Create>::Install(target, CreateLibrary);
    if (status != MH_OK)
        UnityLog::LogError("Pipeline library lifetime hook failed: %s.\n", MH_StatusToString(status));
}
