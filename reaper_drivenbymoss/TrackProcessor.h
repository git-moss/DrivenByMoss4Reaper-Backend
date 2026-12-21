// Copyright (c) 2018-2026 by Jürgen Moßgraber (www.mossgrabers.de)
// Licensed under LGPLv3 - http://www.gnu.org/licenses/lgpl-3.0.txt

#ifndef _DBM_TRACKPROCESSOR_H_
#define _DBM_TRACKPROCESSOR_H_

#include <initializer_list>

#include "OscProcessor.h"


/**
 * Processes all commands related to tracks.
 */
class TrackProcessor : public OscProcessor
{
public:
	TrackProcessor(Model& aModel);

	void Process(std::deque<std::string>& path) noexcept override;
	void Process(std::deque<std::string>& path, int value) override;
	void Process(std::deque<std::string>& path, double value) override;
	void Process(std::deque<std::string>& path, const std::string& value) noexcept override;
	void Process(std::deque<std::string>& path, const std::vector<std::string>& values) override;

private:
	void CreateMidiClip(ReaProject* project, MediaTrack* track, int beats, bool record) noexcept;
	void RecordMidiClip(ReaProject* project, MediaTrack* track) noexcept;

	void ScrollTrackIntoView(MediaTrack* leftmosttrack) noexcept;
	void SetColorOfTrack(ReaProject* project, MediaTrack* track, const std::string& value) noexcept;
	void SetIsActivated(ReaProject* project, MediaTrack* track, bool enable) noexcept;
	void SetInputQuantization(ReaProject* project, MediaTrack* track, double resolution) noexcept;
	void MovePinnedTrack(ReaProject* project, bool moveNext) noexcept;
	template<typename F>
	void ExecuteOnTrack(ReaProject* project, MediaTrack* track, F&& f) noexcept;
	void ExecuteActionsOnTrack(ReaProject* project, MediaTrack* track, std::initializer_list<int> actions) noexcept;
	void DeleteAllAutomationEnvelopes(ReaProject* project, MediaTrack* track) noexcept;
	int GetTrackIndex(ReaProject* project, int dawTrackIndex) const noexcept;
	MediaItem* GetClip(MediaTrack* track, int clipIndex) const noexcept;
};

#endif /* _DBM_TRACKPROCESSOR_H_ */
