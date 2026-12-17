#include <stddef.h>
#include <d3d12.h>

#define SLOT(type, method) const size_t RasterSlot##method = offsetof(type##Vtbl, method) / sizeof(void*)
SLOT(ID3D12Device1, CreatePipelineLibrary);
SLOT(ID3D12PipelineLibrary, LoadGraphicsPipeline);
SLOT(ID3D12Resource, Map);
SLOT(ID3D12Resource, Unmap);
SLOT(ID3D12GraphicsCommandList, SetPipelineState);
SLOT(ID3D12GraphicsCommandList, SetGraphicsRootConstantBufferView);
SLOT(ID3D12GraphicsCommandList, DrawIndexedInstanced);
SLOT(ID3D12GraphicsCommandList, ExecuteIndirect);
