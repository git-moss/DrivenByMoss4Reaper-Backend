// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#ifndef _DBM_READERWRITERQUEUE_H_
#define _DBM_READERWRITERQUEUE_H_

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>

#include "CodeAnalysis.h"


/**
 * Lock-free queue for MIDI messages of any length with exactly one producer and one consumer thread. All
 * memory is allocated in the constructor, therefore adding a message does neither block nor allocate and
 * can be done on the audio thread. The order of all messages (short and system exclusive) is kept.
 *
 * Each message is stored as a header (device ID and size) followed by the data, padded to 8 bytes. If a
 * message does not fit at the end of the buffer, a padding marker is written and the message is stored at
 * the start of the buffer.
 *
 * @param Capacity The size of the buffer in bytes, must be a power of two
 */
template<size_t Capacity>
class MidiRingBuffer
{
public:
	// The maximum size of a message, larger ones are ignored
	static constexpr uint32_t MAX_MESSAGE_SIZE = 65536;

	static_assert((Capacity& (Capacity - 1)) == 0, "Capacity must be a power of two");
	static_assert(Capacity >= 4 * (MAX_MESSAGE_SIZE + 8), "Capacity must hold several of the largest messages");


	// All memory is allocated in advance, only throws if there is not enough memory
	DISABLE_WARNING_PUSH
	DISABLE_WARNING_DEFAULT_CTOR_CAN_THROW
	MidiRingBuffer() : buffer(std::make_unique<uint8_t[]>(Capacity))
	{
		// Intentionally empty
	}
	DISABLE_WARNING_POP

	MidiRingBuffer(const MidiRingBuffer&) = delete;
	MidiRingBuffer& operator=(const MidiRingBuffer&) = delete;
	MidiRingBuffer(MidiRingBuffer&&) = delete;
	MidiRingBuffer& operator=(MidiRingBuffer&&) = delete;
	~MidiRingBuffer() = default;


	/**
	 * Add a message. Must only be called from the producer thread. Does neither block nor allocate.
	 *
	 * @param deviceID The ID of the device which received the message
	 * @param data The data of the message
	 * @param size The number of bytes of the message
	 * @return False if the message is empty or too large or if the queue is full. In the latter case the
	 *         message is counted as dropped
	 */
	bool Push(uint32_t deviceID, const uint8_t* data, uint32_t size) noexcept
	{
		if (data == nullptr || size == 0 || size > MAX_MESSAGE_SIZE)
			return false;

		const size_t tailPosition = this->tail.load(std::memory_order_relaxed);
		const size_t headPosition = this->head.load(std::memory_order_acquire);

		// All offsets are multiples of 8, therefore there is always room for a header before the end
		const size_t offset = tailPosition & MASK;
		const size_t spaceToEnd = Capacity - offset;
		const size_t recordSize = GetRecordSize(size);
		const bool needsWrap = recordSize > spaceToEnd;
		const size_t requiredSpace = needsWrap ? spaceToEnd + recordSize : recordSize;
		if (requiredSpace > Capacity - (tailPosition - headPosition))
		{
			this->dropped.fetch_add(1, std::memory_order_relaxed);
			return false;
		}

		size_t writeOffset = offset;
		if (needsWrap)
		{
			this->WriteHeader(offset, 0, PADDING);
			writeOffset = 0;
		}
		this->WriteHeader(writeOffset, deviceID, size);
		DISABLE_WARNING_PUSH
		// Raw ring buffer, offsets are checked by the queue logic
		DISABLE_WARNING_NO_POINTER_ARITHMETIC
		std::memcpy(this->buffer.get() + writeOffset + HEADER_SIZE, data, size);
		DISABLE_WARNING_POP

		// Make the message visible to the consumer
		this->tail.store(tailPosition + requiredSpace, std::memory_order_release);
		return true;
	}


	/**
	 * Hand all messages, which are available when the method is called, to the given function. Must only
	 * be called from the consumer thread. The data is only valid during the call of the function.
	 *
	 * @param handler Called with the device ID, a pointer to the data and the size of each message
	 */
	template<typename Handler>
	void PopAll(Handler&& handler)
	{
		size_t headPosition = this->head.load(std::memory_order_relaxed);
		const size_t tailPosition = this->tail.load(std::memory_order_acquire);
		while (headPosition != tailPosition)
		{
			const size_t offset = headPosition & MASK;
			uint32_t deviceID{ 0 };
			uint32_t size{ 0 };
			this->ReadHeader(offset, deviceID, size);
			if (size == PADDING)
				headPosition += Capacity - offset;
			else
			{
				const size_t nextPosition = headPosition + GetRecordSize(size);
				try
				{
					DISABLE_WARNING_PUSH
					// Raw ring buffer, offsets are checked by the queue logic
					DISABLE_WARNING_NO_POINTER_ARITHMETIC
					handler(deviceID, this->buffer.get() + offset + HEADER_SIZE, size);
					DISABLE_WARNING_POP
				}
				catch (...)
				{
					// Skip the message, otherwise it would be handled again and again
					this->head.store(nextPosition, std::memory_order_release);
					throw;
				}
				headPosition = nextPosition;
			}

			// Free the space for the producer
			this->head.store(headPosition, std::memory_order_release);
		}
	}


	/**
	 * Get the number of messages which were dropped since the last call since the queue was full.
	 *
	 * @return The number of dropped messages
	 */
	uint32_t TakeDroppedCount() noexcept
	{
		return this->dropped.exchange(0);
	}


private:
	static constexpr size_t MASK = Capacity - 1;
	static constexpr size_t HEADER_SIZE = 8;
	static constexpr uint32_t PADDING = 0xFFFFFFFF;

	std::unique_ptr<uint8_t[]> buffer;
	// Positions are not wrapped. The head is only written by the consumer, the tail only by the producer
	std::atomic<size_t> head{ 0 };
	std::atomic<size_t> tail{ 0 };
	std::atomic<uint32_t> dropped{ 0 };


	static constexpr size_t GetRecordSize(uint32_t size) noexcept
	{
		return HEADER_SIZE + ((static_cast<size_t>(size) + 7) & ~static_cast<size_t>(7));
	}


	void WriteHeader(size_t offset, uint32_t deviceID, uint32_t size) noexcept
	{
		const uint32_t header[2] = { deviceID, size };
		DISABLE_WARNING_ARRAY_POINTER_DECAY
		DISABLE_WARNING_PUSH
		// Raw ring buffer, offsets are checked by the queue logic
		DISABLE_WARNING_NO_POINTER_ARITHMETIC
		std::memcpy(this->buffer.get() + offset, header, HEADER_SIZE);
		DISABLE_WARNING_POP
	}


	void ReadHeader(size_t offset, uint32_t& deviceID, uint32_t& size) const noexcept
	{
		uint32_t header[2] = {};
		DISABLE_WARNING_ARRAY_POINTER_DECAY
		DISABLE_WARNING_PUSH
		// Raw ring buffer, offsets are checked by the queue logic
		DISABLE_WARNING_NO_POINTER_ARITHMETIC
		std::memcpy(header, this->buffer.get() + offset, HEADER_SIZE);
		DISABLE_WARNING_POP
		deviceID = header[0];
		size = header[1];
	}
};

#endif /* _DBM_READERWRITERQUEUE_H_ */
