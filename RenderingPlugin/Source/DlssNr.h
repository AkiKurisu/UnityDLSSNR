#pragma once

#include <cstdint>

struct ID3D12Device;
struct ID3D12Resource;

namespace unityrhi
{
namespace wire { struct DlssNrDispatchPayload; }
struct ReplayContext;

bool InitializeDlssNr(ID3D12Device* device);
void ShutdownDlssNr();
void TickDlssNr();
int32_t CreateDlssNrInstance();
void DestroyDlssNrInstance(int32_t instanceId);
bool BindDlssNrTexturePair(int32_t instanceId, uint32_t pair, ID3D12Resource* source, ID3D12Resource* destination);
bool DispatchDlssNr(const wire::DlssNrDispatchPayload& command, ReplayContext& context);
int32_t DlssNrLastCreateResult();
int32_t DlssNrLastEvaluateResult();
}
