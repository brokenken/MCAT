#pragma once

namespace mcat
{
    // GetExtendedTcpTable can report a larger size between the initial query and the read.
    // Never use a partial snapshot or fall back to a previously trusted listener.
    template <class Buffer, class Query>
    bool readListenerSnapshot(Buffer& bytes, unsigned long insufficientBuffer, Query query)
    {
        unsigned long size = 0;
        if (query(nullptr, &size) != insufficientBuffer)
            return false;
        for (int attempt = 0; attempt < 3; ++attempt)
        {
            if (size == 0 || size > 16 * 1024 * 1024)
                return false;
            const auto capacity = size;
            using Size = decltype(bytes.size());
            bytes.resize(static_cast<Size>(capacity));
            const auto result = query(bytes.data(), &size);
            if (result == 0)
            {
                if (size == 0 || size > capacity)
                    return false;
                bytes.resize(static_cast<Size>(size));
                return true;
            }
            if (result != insufficientBuffer || size <= capacity)
                return false;
        }
        return false;
    }
} // namespace mcat
