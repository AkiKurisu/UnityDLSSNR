#pragma once
#include <d3d12.h>

struct UnityRhiRasterObserver
{
    void (*pipeline)(const D3D12_GRAPHICS_PIPELINE_STATE_DESC*, ID3D12PipelineState*);
    void (*map)(ID3D12Resource*, void*);
    void (*unmap)(ID3D12Resource*);
    void (*reset)(ID3D12GraphicsCommandList*, ID3D12PipelineState*);
    void (*set)(ID3D12GraphicsCommandList*, ID3D12PipelineState*);
    void (*constant)(ID3D12GraphicsCommandList*, UINT, D3D12_GPU_VIRTUAL_ADDRESS);
    ID3D12PipelineState* (*select)(ID3D12GraphicsCommandList*, bool indirect, ID3D12PipelineState** previous);
};

#ifdef GfxPluginIllusionRHI_EXPORTS
#define RASTER_API extern "C" __declspec(dllexport)
#else
#define RASTER_API extern "C" __declspec(dllimport)
#endif
RASTER_API bool UnityRhiRegisterRasterObserver(ID3D12Device* device, const UnityRhiRasterObserver* observer);
RASTER_API bool UnityRhiObserveRasterCommands(ID3D12GraphicsCommandList* list);
RASTER_API void UnityRhiPauseRasterObserver(const UnityRhiRasterObserver* observer);
RASTER_API void UnityRhiUnregisterRasterObserver(const UnityRhiRasterObserver* observer);
#undef RASTER_API

void CaptureRasterPipeline(const D3D12_GRAPHICS_PIPELINE_STATE_DESC*, ID3D12PipelineState*);
void RecordRasterPipeline(ID3D12GraphicsCommandList*, ID3D12PipelineState*, bool reset);
void ShutdownRasterObserver();
bool ObservePipelineBinding(ID3D12GraphicsCommandList* list);
