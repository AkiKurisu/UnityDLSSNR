#include <windows.h>
#include <d3dx12_core.h>
#include <wrl/client.h>
#include <MinHook.h>
#include "TargetFunctionHook.h"
#include "RasterObserver.h"
#include <atomic>
#include <mutex>
#include <shared_mutex>

using Microsoft::WRL::ComPtr;
extern "C" const size_t RasterSlotLoadGraphicsPipeline;
extern "C" const size_t RasterSlotMap;
extern "C" const size_t RasterSlotUnmap;
extern "C" const size_t RasterSlotSetGraphicsRootConstantBufferView;
extern "C" const size_t RasterSlotDrawIndexedInstanced;
extern "C" const size_t RasterSlotExecuteIndirect;

namespace
{
using List = ID3D12GraphicsCommandList;
using Pso = ID3D12PipelineState;
using Resource = ID3D12Resource;
using Desc = D3D12_GRAPHICS_PIPELINE_STATE_DESC;
using Library = ID3D12PipelineLibrary;

std::shared_mutex gate;
std::atomic<const UnityRhiRasterObserver*> current;
std::atomic<bool> drawing;
thread_local bool replacing = false;

void ClearObserver()
{
    drawing.store(false, std::memory_order_release);
    current.store(nullptr, std::memory_order_release);
}

template<class F>
void Notify(F callback)
{
    if (!current.load(std::memory_order_acquire) || replacing) return;
    std::shared_lock lock(gate);
    if (auto observer = current.load(std::memory_order_relaxed)) callback(*observer);
}

template<class F, class T>
bool Install(T* object, size_t slot, typename TargetFunctionHook<F>::Handler handler)
{
    return TargetFunctionHook<F>::Install((*reinterpret_cast<void***>(object))[slot], handler) == MH_OK;
}

using Load = HRESULT(STDMETHODCALLTYPE*)(Library*, LPCWSTR, const Desc*, REFIID, void**);
HRESULT STDMETHODCALLTYPE Loaded(Load original, Library* lib, LPCWSTR name, const Desc* desc, REFIID iid, void** result)
{
    HRESULT hr = original(lib, name, desc, iid, result);
    if (SUCCEEDED(hr) && result && *result && iid == __uuidof(Pso))
        CaptureRasterPipeline(desc, static_cast<Pso*>(*result));
    return hr;
}

using Map = HRESULT(STDMETHODCALLTYPE*)(Resource*, UINT, const D3D12_RANGE*, void**);
HRESULT STDMETHODCALLTYPE Mapped(Map original, Resource* resource, UINT index, const D3D12_RANGE* range, void** data)
{
    HRESULT hr = original(resource, index, range, data);
    if (SUCCEEDED(hr) && !index && data && *data)
        Notify([&](auto& o) { o.map(resource, *data); });
    return hr;
}

using Unmap = void(STDMETHODCALLTYPE*)(Resource*, UINT, const D3D12_RANGE*);
void STDMETHODCALLTYPE Unmapped(Unmap original, Resource* resource, UINT index, const D3D12_RANGE* range)
{
    if (!index) Notify([&](auto& o) { o.unmap(resource); });
    original(resource, index, range);
}

using Constant = void(STDMETHODCALLTYPE*)(List*, UINT, D3D12_GPU_VIRTUAL_ADDRESS);
void STDMETHODCALLTYPE Bound(Constant original, List* list, UINT slot, D3D12_GPU_VIRTUAL_ADDRESS address)
{
    original(list, slot, address);
    Notify([&](auto& o) { o.constant(list, slot, address); });
}

template<class F>
void Draw(List* list, bool indirect, F submit)
{
    if (!drawing.load(std::memory_order_acquire) || replacing) return submit();
    std::shared_lock lock(gate);
    auto observer = drawing.load(std::memory_order_relaxed) ? current.load(std::memory_order_relaxed) : nullptr;
    Pso* previous = nullptr;
    auto selected = observer ? observer->select(list, indirect, &previous) : nullptr;
    if (!selected || !previous)
    {
        lock.unlock();
        return submit();
    }

    // The temporary binds must not overwrite the client's recorded Unity state.
    replacing = true;
    list->SetPipelineState(selected);
    submit();
    list->SetPipelineState(previous);
    replacing = false;
}

using Indexed = void(STDMETHODCALLTYPE*)(List*, UINT, UINT, UINT, INT, UINT);
void STDMETHODCALLTYPE DrawIndexed(Indexed original, List* list, UINT n, UINT m, UINT start, INT base, UINT first)
{
    Draw(list, false, [&] { original(list, n, m, start, base, first); });
}

using Indirect = void(STDMETHODCALLTYPE*)(List*, ID3D12CommandSignature*, UINT, Resource*, UINT64, Resource*, UINT64);
void STDMETHODCALLTYPE Execute(Indirect original, List* list, ID3D12CommandSignature* signature,
    UINT count, Resource* arguments, UINT64 offset, Resource* counter, UINT64 counterOffset)
{
    auto submit = [&] { original(list, signature, count, arguments, offset, counter, counterOffset); };
    if (count == 1) Draw(list, true, submit);
    else submit();
}
}

void CaptureRasterPipeline(const Desc* desc, Pso* state)
{
    Notify([&](auto& o) { o.pipeline(desc, state); });
}

void RecordRasterPipeline(List* list, Pso* state, bool reset)
{
    Notify([&](auto& o) { (reset ? o.reset : o.set)(list, state); });
}

bool UnityRhiRegisterRasterObserver(ID3D12Device* device, const UnityRhiRasterObserver* observer)
{
    if (!device || !observer || !observer->pipeline || !observer->map || !observer->unmap ||
        !observer->reset || !observer->set || !observer->constant || !observer->select) return false;
    std::unique_lock lock(gate);
    if (auto registered = current.load()) return registered == observer;

    ComPtr<ID3D12Device1> device1;
    ComPtr<Library> library;
    if (FAILED(device->QueryInterface(IID_PPV_ARGS(&device1))) ||
        FAILED(device1->CreatePipelineLibrary(nullptr, 0, IID_PPV_ARGS(&library))) ||
        !Install<Load>(library.Get(), RasterSlotLoadGraphicsPipeline, Loaded)) return false;

    const CD3DX12_HEAP_PROPERTIES heap(D3D12_HEAP_TYPE_UPLOAD);
    const auto desc = CD3DX12_RESOURCE_DESC::Buffer(4096);
    ComPtr<Resource> buffer;
    if (FAILED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
            D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&buffer))) ||
        !Install<Map>(buffer.Get(), RasterSlotMap, Mapped) ||
        !Install<Unmap>(buffer.Get(), RasterSlotUnmap, Unmapped)) return false;
    current.store(observer, std::memory_order_release);
    return true;
}

bool UnityRhiObserveRasterCommands(List* list)
{
    std::unique_lock lock(gate);
    if (!list || !current.load() || !ObservePipelineBinding(list) ||
        !Install<Constant>(list, RasterSlotSetGraphicsRootConstantBufferView, Bound) ||
        !Install<Indexed>(list, RasterSlotDrawIndexedInstanced, DrawIndexed) ||
        !Install<Indirect>(list, RasterSlotExecuteIndirect, Execute)) return false;
    drawing.store(true, std::memory_order_release);
    return true;
}

// Unity may reuse its cached PSOs and persistently mapped buffers across Play sessions.
void UnityRhiPauseRasterObserver(const UnityRhiRasterObserver* observer)
{
    std::unique_lock lock(gate);
    if (current.load() == observer) drawing.store(false, std::memory_order_release);
}

// Trampolines belong to the host, not to the shorter-lived observer.
void UnityRhiUnregisterRasterObserver(const UnityRhiRasterObserver* observer)
{
    std::unique_lock lock(gate);
    if (current.load() == observer) ClearObserver();
}

void ShutdownRasterObserver()
{
    std::unique_lock lock(gate);
    ClearObserver();
}
