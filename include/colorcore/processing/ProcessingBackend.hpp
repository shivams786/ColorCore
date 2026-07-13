#pragma once

namespace colorcore::processing {

enum class ProcessingBackend {
    Scalar,
    MultithreadedScalar,
    SSE41,
    AVX2,
    Automatic
};

} // namespace colorcore::processing
