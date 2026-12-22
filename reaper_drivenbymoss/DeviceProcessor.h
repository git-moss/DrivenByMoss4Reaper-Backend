// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#ifndef _DBM_DEVICEPROCESSOR_H_
#define _DBM_DEVICEPROCESSOR_H_

#include "OscProcessor.h"
#include "Model.h"


/**
 * Processes all commands related to devices.
 */
class DeviceProcessor : public OscProcessor
{
public:
	DeviceProcessor(Model& aModel);

	void Process(std::deque<std::string>& path) noexcept override;
	void Process(std::deque<std::string>& path, int value) noexcept override;
	void Process(std::deque<std::string>& path, double value) noexcept override;
	void Process(std::deque<std::string>& path, const std::string& value) noexcept override;

	void Process(std::deque<std::string>& path, const std::vector<std::string>& values) noexcept override {};

protected:
	virtual int GetSelectedDeviceAddress(MediaTrack* track) noexcept;

private:
	void AddDeviceToContainer(ReaProject* project, MediaTrack* track, int address, const char* deviceName) noexcept;
};


/**
 * Processes all commands related to the first instrument device of a track.
 */
class InstrumentDeviceProcessor : public DeviceProcessor
{
public:
	InstrumentDeviceProcessor(Model& aModel) : DeviceProcessor(aModel) {};

protected:
	int GetSelectedDeviceAddress(MediaTrack* track) noexcept override;
};

#endif /* _DBM_DEVICEPROCESSOR_H_ */
