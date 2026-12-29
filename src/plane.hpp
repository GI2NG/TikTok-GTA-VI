// L'interface du jeu, vue de screen.cpp : une texture que le jeu vient de finir. (Le reste est dans common.hpp.)
#pragma once
#include <d3d12.h>

// Prépare la texture à une copie, puis la remet comme elle était. `reads` : on copie depuis elle ; sinon, vers elle.
struct Turn {
    void (*call)(const void* self, bool reads, bool open);
    const void* self;
    void operator()(bool reads, bool open) const { call(self, reads, open); }
};
void plane_finished(ID3D12GraphicsCommandList* list, ID3D12Resource* texture, const D3D12_RESOURCE_DESC& desc, const Turn& turn);
