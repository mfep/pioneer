// Copyright © 2008-2027 Pioneer Developers. See AUTHORS.txt for details
// Licensed under the terms of the GPL v3. See licenses/GPL-3.txt

#ifndef _THRUSTER_AUDIO_H
#define _THRUSTER_AUDIO_H

#include "sound/Sound.h"

#include <vector>

class Body;
class Propulsion;

namespace SceneGraph {
	class Model;
	class Thruster;
	class MatrixTransform;
} // namespace SceneGraph

class ThrusterAudio {
public:
	struct Group;

	ThrusterAudio(SceneGraph::Model *model, const Body *body);
	void UpdateThrusterState(vector3f linThrusterState, vector3f angThrusterState);

	const std::vector<Group> &GetGroups() const { return m_groups; }

	struct Group {
		Group() = default;
		~Group();
		Group(const Group &) = delete;
		Group(Group &&);
		Group &operator=(const Group &) = delete;
		Group &operator=(Group &&);

		bool TryAddThruster(SceneGraph::MatrixTransform *xform, SceneGraph::Thruster *thruster);
		void Update(const Body *body, vector3f linThrusterState, vector3f angThrusterState);

		Sound::Event sound_event;
		std::vector<std::pair<SceneGraph::MatrixTransform *, SceneGraph::Thruster *>> thrusters;
		vector3f center_pos { 0.F };
		float scale { 0.F };
	};

private:
	std::vector<Group> m_groups;
	const Body *m_body;
};

#endif /* _THRUSTER_AUDIO_H */
