// Copyright © 2008-2027 Pioneer Developers. See AUTHORS.txt for details
// Licensed under the terms of the GPL v3. See licenses/GPL-3.txt

#include "ThrusterAudio.h"

#include "MathUtil.h"
#include "Pi.h"
#include "scenegraph/MatrixTransform.h"
#include "scenegraph/Model.h"
#include "scenegraph/Thruster.h"

#include <algorithm>
#include <numeric>

namespace {

	constexpr float group_distance_threshold = 10.F;
	constexpr float group_dir_threshold = 0.9F;

	float CalcScaleAvg(SceneGraph::MatrixTransform *xform)
	{
		const matrix4x4f M = xform->CalcGlobalTransform();
		const float sx = vector3f(M[0], M[1], M[2]).Length();
		const float sy = vector3f(M[4], M[5], M[6]).Length();
		const float sz = vector3f(M[8], M[9], M[10]).Length();
		const float scaleAvg = (sx + sy + sz) / 3.0f;
		return scaleAvg;
	}

} // namespace

ThrusterAudio::ThrusterAudio(SceneGraph::Model *model, const Body *body) : m_body(body)
{
	std::vector<std::pair<SceneGraph::MatrixTransform *, SceneGraph::Thruster *>> mounts;
	model->GatherThrusterMounts(mounts);

	// Sort by scale, descending, in order to select the large thrusters as main sound sources
	std::sort(mounts.begin(), mounts.end(), [](auto &&lhs, auto &&rhs) -> bool {
		const float l_scale = CalcScaleAvg(lhs.first);
		const float r_scale = CalcScaleAvg(rhs.first);
		return l_scale > r_scale;
	});

	// Simple N^2 algorithm to merge close equidirectional thrusters to a single group
	for (auto [xform, thruster] : mounts) {
		const bool added_to_group = std::any_of(m_groups.begin(), m_groups.end(), [&](Group &group) {
			return group.TryAddThruster(xform, thruster);
		});

		if (!added_to_group) {
			m_groups.emplace_back(Group {}).TryAddThruster(xform, thruster);
		}
	}

	for (Group &group : m_groups) {
		group.scale = std::sqrtf(group.scale);
	}
}

void ThrusterAudio::UpdateThrusterState(vector3f linThrusterState, vector3f angThrusterState)
{
	for (Group &group : m_groups) {
		group.Update(m_body, linThrusterState, angThrusterState);
	}
}

ThrusterAudio::Group::~Group()
{
	sound_event.Stop();
}

ThrusterAudio::Group::Group(Group &&other) : sound_event(std::exchange(other.sound_event, Sound::Event {})), thrusters(std::move(other.thrusters)), center_pos(other.center_pos), scale(other.scale)
{
}

ThrusterAudio::Group &ThrusterAudio::Group::operator=(Group &&other)
{
	sound_event = std::exchange(other.sound_event, Sound::Event {});
	thrusters = std::move(other.thrusters);
	center_pos = other.center_pos;
	scale = other.scale;
	return *this;
}

bool ThrusterAudio::Group::TryAddThruster(SceneGraph::MatrixTransform *xform, SceneGraph::Thruster *thruster)
{
	if (thrusters.empty()) {
		thrusters.emplace_back(xform, thruster);
		center_pos = xform->CalcGlobalTransform().GetTranslate();
		const float current_scale = CalcScaleAvg(xform);
		scale = current_scale * current_scale;
		return true;
	}

	// Don't combine linear and non linear thrusters in a group
	if (thrusters.front().second->IsLinearOnly() != thruster->IsLinearOnly()) {
		return false;
	}

	// Don't combine thrusters that fire in different directions
	const vector3f group_dir = thrusters.front().second->GetDirection();
	if (group_dir.Dot(thruster->GetDirection()) < group_dir_threshold) {
		return false;
	}

	// Don't combine thrusters that are far away
	if ((center_pos - xform->CalcGlobalTransform().GetTranslate()).Length() > group_distance_threshold) {
		return false;
	}

	thrusters.emplace_back(xform, thruster);
	const float current_scale = CalcScaleAvg(xform);
	scale += current_scale * current_scale;

	// Re-calculate center
	center_pos = std::accumulate(thrusters.begin(), thrusters.end(), vector3f(0.F), [](vector3f lhs, auto &&rhs) {
		return lhs + rhs.first->CalcGlobalTransform().GetTranslate();
	}) / static_cast<float>(thrusters.size());

	return true;
}

void ThrusterAudio::Group::Update(const Body *body, vector3f linThrusterState, vector3f angThrusterState)
{
	constexpr float scale_max = 20.F;
	static const float thruster_gain_max = std::powf(10.F, -10.F / 20.F); // - 10 dB

	const float avg_power = std::accumulate(thrusters.begin(), thrusters.end(), 0.F, [&](float lhs, auto &&rhs) {
		return lhs + Clamp(rhs.second->ComputeReactionPower(linThrusterState, angThrusterState), 0.F, 1.F);
	}) / static_cast<float>(thrusters.size());
	const float volume = Clamp(avg_power * scale / scale_max, 0.F, 1.F);

	// We need to start/stop the event here to support dynamic switching between the audio backends
	if (volume > 0.F && !sound_event.IsPlaying()) {
		const char *fx {};
		if (scale < 3.F) {
			fx = "Thruster_Small";
		} else if (scale < 10.F) {
			fx = "Thruster_Medium";
		} else {
			fx = "Thruster_large";
		}
		sound_event.Play(fx, 0.F, 0.F, Sound::OP_REPEAT);
		sound_event.AttachToBody(body, center_pos);

		// Randomize start offset and pitch to avoid phasing of similar thrusters
		sound_event.SetPlaybackOffset(static_cast<float>(Pi::rng.Double(0.5)));
		sound_event.SetPitch(static_cast<float>(Pi::rng.Double_closed(0.95, 1.05)));
	}
	sound_event.SetVolume(volume * thruster_gain_max);
}
