#pragma once

#include <DirectXMath.h>

namespace gbrender {

inline DirectX::XMMATRIX InstanceWorldMatrix(
    DirectX::FXMMATRIX partWorld, bool verticesAlreadyHalfSized) {
    if (verticesAlreadyHalfSized) return partWorld;
    return DirectX::XMMatrixScaling(0.5f, 0.5f, 0.5f) * partWorld;
}

} // namespace gbrender
