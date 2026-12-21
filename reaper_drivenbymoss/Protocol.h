// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#ifndef _DBM_PROTOCOL_H_
#define _DBM_PROTOCOL_H_

#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#include "WrapperGSL.h"


/**
 * The messages which are exchanged with the Java process. Must be identical to the constants in MessageType.java!
 * Note: the name Protocol is already used by Objective-C on MacOS.
 */
namespace ProcessProtocol
{
	// Increase if anything in the protocol is changed
	constexpr std::int32_t PROTOCOL_VERSION{ 1 };
	// Length (4), type (1) and request number (4)
	constexpr std::size_t HEADER_SIZE{ 9 };
	// A larger length means that the data stream is broken
	constexpr std::uint32_t MAX_MESSAGE_LENGTH{ 64 * 1024 * 1024 };

	enum class MessageType : std::uint8_t
	{
		// Used in both directions
		Hello = 1,
		Response = 2,

		// Backend -> Java
		Startup = 10,
		AddDevice = 11,
		StartInfrastructure = 12,
		DisplayWindow = 13,
		DisplayProjectWindow = 14,
		DisplayParameterWindow = 15,
		RestartControllers = 16,
		UpdateModel = 17,
		SetDefaultDocumentSettings = 18,
		GetFormattedDocumentSettings = 19,
		SetFormattedDocumentSettings = 20,
		MidiEvent = 21,
		Shutdown = 22,

		// Java -> Backend
		ProcessNoArg = 50,
		ProcessStringArg = 51,
		ProcessStringArgs = 52,
		ProcessIntArg = 53,
		ProcessDoubleArg = 54,
		EnableUpdates = 55,
		DelayUpdates = 56,
		ProcessMidiArg = 57,
		GetMidiInputs = 58,
		GetMidiOutputs = 59,
		OpenMidiInput = 60,
		OpenMidiOutput = 61,
		CloseMidiInput = 62,
		CloseMidiOutput = 63,
		SendMidiData = 64,
		SetNoteInputFilters = 65,
		SetNoteInputKeyTable = 66,
		SetNoteInputVelocityTable = 67,
		InfrastructureStarted = 68
	};


	/**
	 * Creates a message. All numbers are big-endian.
	 */
	class MessageWriter
	{
	public:
		explicit MessageWriter(MessageType type, std::int32_t request = 0)
		{
			this->WriteInt(0);
			this->WriteByte(static_cast<std::uint8_t>(type));
			this->WriteInt(request);
		}

		MessageWriter& WriteByte(std::uint8_t value)
		{
			this->buffer.push_back(value);
			return *this;
		}

		MessageWriter& WriteInt(std::int32_t value)
		{
			const std::uint32_t v = gsl::narrow_cast<std::uint32_t>(value);
			for (int shift = 24; shift >= 0; shift -= 8)
				this->buffer.push_back(gsl::narrow_cast<std::uint8_t>(v >> shift));
			return *this;
		}

		MessageWriter& WriteBytes(const void* data, std::size_t size)
		{
			this->WriteInt(gsl::narrow_cast<std::int32_t>(size));
			const gsl::span<const std::uint8_t> bytes{ static_cast<const std::uint8_t*>(data), size };
			this->buffer.insert(this->buffer.end(), bytes.begin(), bytes.end());
			return *this;
		}

		MessageWriter& WriteString(const std::string& text)
		{
			return this->WriteBytes(text.data(), text.size());
		}

		/**
		 * Finish the message. The writer must not be used anymore.
		 *
		 * @return The full message including the header
		 */
		std::vector<std::uint8_t> Finish()
		{
			const std::uint32_t length = gsl::narrow_cast<std::uint32_t>(this->buffer.size() - 4);
			for (std::size_t i = 0; i < 4; i++)
				this->buffer.at(i) = gsl::narrow_cast<std::uint8_t>(length >> (24 - 8 * i));
			return std::move(this->buffer);
		}

	private:
		std::vector<std::uint8_t> buffer;
	};


	/**
	 * Reads the data of a message. Throws an exception if there is not enough data.
	 */
	class MessageReader
	{
	public:
		explicit MessageReader(const std::vector<std::uint8_t>& theData) noexcept : data(theData)
		{
			// Intentionally empty
		}

		std::uint8_t ReadByte()
		{
			return this->Next(1).front();
		}

		std::int32_t ReadInt()
		{
			return gsl::narrow_cast<std::int32_t>(ToUInt32(this->Next(4)));
		}

		double ReadDouble()
		{
			const gsl::span<const std::uint8_t> bytes = this->Next(8);
			const std::uint64_t bits = (static_cast<std::uint64_t>(ToUInt32(bytes.first(4))) << 32) | ToUInt32(bytes.subspan(4));
			double value;
			std::memcpy(&value, &bits, sizeof(value));
			return value;
		}

		std::vector<std::uint8_t> ReadBytes()
		{
			const std::size_t size = this->ReadSize();
			const gsl::span<const std::uint8_t> bytes = this->Next(size);
			return std::vector<std::uint8_t>(bytes.begin(), bytes.end());
		}

		std::string ReadString()
		{
			const std::size_t size = this->ReadSize();
			const gsl::span<const std::uint8_t> bytes = this->Next(size);
			return std::string(bytes.begin(), bytes.end());
		}

		static std::uint32_t ToUInt32(gsl::span<const std::uint8_t> bytes) noexcept
		{
			return (static_cast<std::uint32_t>(bytes[0]) << 24) | (static_cast<std::uint32_t>(bytes[1]) << 16) | (static_cast<std::uint32_t>(bytes[2]) << 8) | bytes[3];
		}

	private:
		const std::vector<std::uint8_t>& data;
		std::size_t position{ 0 };

		std::size_t ReadSize()
		{
			const std::int32_t size = this->ReadInt();
			if (size < 0)
				throw std::runtime_error("Negative size in message.");
			return static_cast<std::size_t>(size);
		}

		gsl::span<const std::uint8_t> Next(std::size_t size)
		{
			if (size > this->data.size() - this->position)
				throw std::runtime_error("Message is too short.");
			const gsl::span<const std::uint8_t> result = gsl::span<const std::uint8_t>(this->data).subspan(this->position, size);
			this->position += size;
			return result;
		}
	};
}

#endif /* _DBM_PROTOCOL_H_ */
