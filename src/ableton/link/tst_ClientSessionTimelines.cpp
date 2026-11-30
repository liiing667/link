/* Copyright 2016, Ableton AG, Berlin. All rights reserved.
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 *  If you would like to incorporate Link into a proprietary software application,
 *  please contact <link-devs@ableton.com>.
 */

#include <ableton/link/ClientSessionTimelines.hpp>
#include <ableton/test/CatchWrapper.hpp>

namespace ableton
{
namespace link
{

TEST_CASE("ClientSessionTimelines")
{
  using std::chrono::microseconds;

  // Make the constants non-zero to make sure we're not hiding bugs
  const auto b0 = Beats{-1.};
  const auto t0 = microseconds{-1};
  const auto xform = GhostXForm{1., microseconds{-1000000}};

  SECTION("Session->Client | UpdatesTempo")
  {
    const auto curClient = Timeline{Tempo{60.}, b0, t0};
    const auto session = Timeline{Tempo{90.}, b0, xform.hostToGhost(t0)};
    const auto newClient = updateClientTimelineFromSession(curClient, session, t0, xform);
    CHECK(newClient.tempo == Tempo{90.});
  }

  SECTION("Session->Client | PreservesClientBeatMagnitude")
  {
    const auto curClient = Timeline{Tempo{60.}, b0, t0};
    const auto session = Timeline{Tempo{120.}, Beats{12.32}, microseconds{-123456789}};
    // Transition to the session timeline at t1
    const auto t1 = t0 + microseconds{5000000};
    const auto b1 = curClient.toBeats(t1);
    const auto newClient = updateClientTimelineFromSession(curClient, session, t1, xform);
    // The new client timeline should have the same magnitude as the old
    // one at the transition point
    CHECK(newClient.toBeats(t1) == b1);
    // At t1 + dt, the new tempo should be in effect
    CHECK(newClient.toBeats(t1 + microseconds{1000000}) == b1 + Beats{2.});
  }

  SECTION("Session->Client | AtDifferentTimesGivesSameResult")
  {
    // When the session tempo already matches the client tempo, two
    // conversions from the same session at different times must yield
    // identical timelines — both re-anchor to the session beat-zero.
    const auto session = Timeline{Tempo{120.}, Beats{-11.}, microseconds{-12356789}};
    const auto curClient = Timeline{session.tempo, Beats{3.}, microseconds{50000}};

    const auto t1 = t0 + microseconds{5000000};
    const auto t2 = t1 + microseconds{6849353};

    const auto updated1 = updateClientTimelineFromSession(curClient, session, t1, xform);
    const auto updated2 = updateClientTimelineFromSession(updated1, session, t2, xform);
    CHECK(updated1 == updated2);
  }

  SECTION("Session->Client | TempoChangePreservesPhaseReference")
  {
    // When the session tempo differs from the client tempo, the first
    // conversion preserves the client beatOrigin so that phase-encoded
    // beats do not jump. A second conversion with the (now matching)
    // tempo re-anchors to the session beat-zero.
    const auto curClient = Timeline{Tempo{60.}, b0, t0};
    const auto session = Timeline{Tempo{120.}, Beats{-11.}, microseconds{-12356789}};

    const auto t1 = t0 + microseconds{5000000};
    const auto t2 = t1 + microseconds{6849353};

    const auto updated1 = updateClientTimelineFromSession(curClient, session, t1, xform);
    const auto updated2 = updateClientTimelineFromSession(updated1, session, t2, xform);

    // After the tempo change the timelines may differ in their origin
    // (beatOrigin/timeOrigin) but they must be colinear — i.e. they
    // must map time to beats identically.
    const auto dt = microseconds{1000000};
    CHECK(updated1.toBeats(t1) == updated2.toBeats(t1));
    CHECK(updated1.toBeats(t1 + dt) == updated2.toBeats(t1 + dt));
    CHECK(updated1.toBeats(t1 - dt) == updated2.toBeats(t1 - dt));

    // And crucially the first conversion must have preserved the
    // beatOrigin from the pre-change client, so phase-encoded beats
    // stay continuous.
    CHECK(updated1.beatOrigin == curClient.beatOrigin);
  }

  SECTION("Session->Client | EncodesSessionOrigin")
  {
    const auto curClient = Timeline{Tempo{60.}, b0, t0};
    const auto session = Timeline{Tempo{21.3}, Beats{-421.3}, microseconds{15003240}};
    const auto atTime = microseconds{-1345298};
    const auto newClient = updateClientTimelineFromSession(curClient, session, atTime, xform);

    // When tempo changes the origin drifts from session beat-zero so the
    // phase reference stays continuous; verify that the beat magnitude at
    // the transition point is preserved.
    CHECK(newClient.toBeats(atTime) == curClient.toBeats(atTime));
    CHECK(newClient.beatOrigin == curClient.beatOrigin);
  }

  SECTION("Client->Session | ShiftedForward")
  {
    const auto session = Timeline{Tempo{60.}, b0, t0};
    auto client = Timeline{Tempo{60.}, Beats{111.}, xform.ghostToHost(t0)};
    client = updateClientTimelineFromSession(client, session, t0, xform);
    // Shift the phase one beat forward
    client = shiftClientTimeline(client, Beats{1.});

    const auto newSession =
      updateSessionTimelineFromClient(session, client, xform.ghostToHost(t0), xform);
    CHECK(newSession.toBeats(t0) == b0 + Beats{1.});
  }

  SECTION("Client->Session | ShiftedBackward")
  {
    const auto session = Timeline{Tempo{60.}, b0, t0};
    auto client = Timeline{Tempo{60.}, Beats{983.}, xform.ghostToHost(t0)};
    client = updateClientTimelineFromSession(client, session, t0, xform);
    // Shift the phase one beat backward
    client = shiftClientTimeline(client, Beats{-1.});

    const auto newSession =
      updateSessionTimelineFromClient(session, client, xform.ghostToHost(t0), xform);
    CHECK(newSession.toBeats(t0) == b0 - Beats{1.});
  }

  SECTION("Session->Client->Session | Roundtrip")
  {
    // Roundtrip with matching tempos: session should stay unchanged.
    const auto session = Timeline{Tempo{60.}, b0, t0};
    auto client = Timeline{session.tempo, Beats{432.}, microseconds{5143503}};

    client = updateClientTimelineFromSession(client, session, t0, xform);
    auto newSession =
      updateSessionTimelineFromClient(session, client, microseconds{42905944}, xform);

    CHECK(session == newSession);

    // Verify that a second roundtrip with the same tempo is stable.
    const auto updateTime = microseconds{-35023900};
    newSession = updateSessionTimelineFromClient(newSession, client, updateTime, xform);
    const auto newClient =
      updateClientTimelineFromSession(client, newSession, updateTime, xform);

    CHECK(client == newClient);

    // Verify colinearity: same beat mapping at multiple times.
    const auto dt = microseconds{1000000};
    CHECK(client.toBeats(updateTime) == newClient.toBeats(updateTime));
    CHECK(client.toBeats(updateTime + dt) == newClient.toBeats(updateTime + dt));
  }

  SECTION("Session->Client->Session | RoundtripWithTempoChange")
  {
    // Use a clean origin (0,0) so arithmetic is exact and easy to verify.
    const auto session = Timeline{Tempo{60.}, Beats{0.}, microseconds{0}};
    auto client = Timeline{Tempo{120.}, Beats{0.}, microseconds{0}};

    const auto atTime = microseconds{5000000};
    const auto beatBeforeChange = client.toBeats(atTime);
    client = updateClientTimelineFromSession(client, session, atTime, xform);

    // Phase reference preserved: beatOrigin unchanged.
    CHECK(client.beatOrigin == Beats{0.});
    // Beat magnitude at transition is continuous.
    CHECK(client.toBeats(atTime) == beatBeforeChange);

    // After converging to the session tempo a further roundtrip is stable.
    const auto updateTime = atTime + microseconds{1000000};
    auto newSession =
      updateSessionTimelineFromClient(session, client, updateTime, xform);
    const auto newClient =
      updateClientTimelineFromSession(client, newSession, updateTime, xform);

    CHECK(client == newClient);
    CHECK(client.toBeats(updateTime) == newClient.toBeats(updateTime));
  }

  SECTION("ShiftClientTimelineOrigin")
  {
    const auto shift = Beats{1.1};
    const auto timeline = Timeline{Tempo{60.}, b0, t0};
    CHECK(shiftClientTimeline(timeline, shift).toBeats(t0)
          == timeline.toBeats(t0) + shift);
    CHECK(shiftClientTimeline(timeline, -shift).toBeats(t0)
          == timeline.toBeats(t0) - shift);
  }
}

} // namespace link
} // namespace ableton
