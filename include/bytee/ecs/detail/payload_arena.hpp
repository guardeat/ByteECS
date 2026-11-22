#pragma once

// Stable, aligned storage for values recorded by Commands until flush(). Values are constructed in place and never
// move (a growing byte vector would relocate them with memcpy, which breaks types that point into themselves, such as
// some std::string implementations). Blocks are kept and reused after clear().

#include <bytee/ecs/config.hpp>

#include <cstddef>
#include <memory>
#include <new>
#include <utility>
#include <vector>

namespace bytee::ecs::detail {

class PayloadArena {
private:
    struct Block {
        std::byte* data = nullptr;
        std::size_t size = 0;
        std::size_t alignment = 0;
    };

    static constexpr std::size_t k_block_size = 16 * 1024;
    static constexpr std::size_t k_block_alignment = 64;

    std::vector<Block> blocks_;    // regular blocks, reused after clear()
    std::vector<Block> oversized_; // values larger than a block or more aligned: one block each, freed by clear()
    std::size_t current_ = 0;      // block being filled
    std::size_t offset_ = 0;       // first free byte in it

public:
    PayloadArena() = default;
    PayloadArena(const PayloadArena&) = delete;
    PayloadArena& operator=(const PayloadArena&) = delete;
    PayloadArena(PayloadArena&& other) noexcept
        : blocks_(std::move(other.blocks_))
        , oversized_(std::move(other.oversized_))
        , current_(std::exchange(other.current_, 0))
        , offset_(std::exchange(other.offset_, 0)) {}
    PayloadArena& operator=(PayloadArena&& other) noexcept {
        if (this != &other) {
            release();
            blocks_ = std::move(other.blocks_);
            oversized_ = std::move(other.oversized_);
            current_ = std::exchange(other.current_, 0);
            offset_ = std::exchange(other.offset_, 0);
        }
        return *this;
    }
    ~PayloadArena() { release(); }

    // Uninitialized storage for one value; stays valid until clear().
    [[nodiscard]] std::byte* allocate(std::size_t size, std::size_t alignment) {
        BYTEE_ECS_ASSERT(alignment != 0 && (alignment & (alignment - 1)) == 0, "alignment {} is not a power of two",
                         alignment);
        if (size > k_block_size || alignment > k_block_alignment) {
            oversized_.push_back(new_block(size, alignment));
            return oversized_.back().data;
        }
        while (true) {
            if (current_ == blocks_.size()) {
                blocks_.push_back(new_block(k_block_size, k_block_alignment));
            }
            const std::size_t start = (offset_ + alignment - 1) & ~(alignment - 1);
            if (start + size <= k_block_size) {
                offset_ = start + size;
                return blocks_[current_].data + start;
            }
            ++current_; // the rest of this block stays unused
            offset_ = 0;
        }
    }

    // Forgets every value (they must already be destroyed); keeps the regular blocks for reuse.
    void clear() noexcept {
        for (const Block& block : oversized_) {
            free_block(block);
        }
        oversized_.clear();
        current_ = 0;
        offset_ = 0;
    }

private:
    [[nodiscard]] static Block new_block(std::size_t size, std::size_t alignment) {
        return Block{.data = static_cast<std::byte*>(::operator new(size, std::align_val_t{alignment})),
                     .size = size,
                     .alignment = alignment};
    }

    static void free_block(const Block& block) noexcept {
        ::operator delete(block.data, block.size, std::align_val_t{block.alignment});
    }

    void release() noexcept {
        clear();
        for (const Block& block : blocks_) {
            free_block(block);
        }
        blocks_.clear();
    }
};

} // namespace bytee::ecs::detail
