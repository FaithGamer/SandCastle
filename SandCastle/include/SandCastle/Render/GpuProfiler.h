#pragma once

#include <glad/glad.h>
#include <vector>
#include "SandCastle/Core/std_macros.h"
#include "SandCastle/Core/Time.h"

namespace SandCastle
{
	/// @brief Where the GPU spends a frame, measured with GL timestamp queries.
	/// Renderer2D stamps the end of each phase of its render thread frame (the frame's
	/// clears, the sprite batches, each GPU particle pool, each layer composite, each
	/// post-process pass...), and a section is the GPU time between two stamps.
	/// Results are read back a few frames late and never waited on (a frame whose
	/// results aren't in yet is dropped), then averaged into a Profile every half
	/// second. Render thread only: read it from System::OnImGui. Renderer2D only
	/// stamps outside distrib builds, so the profile stays empty there.
	///
	/// Timestamps follow the GPU timeline, so a section also counts any time the GPU
	/// sat waiting for the render thread to submit the next commands. Renderer2D puts
	/// the render thread's two long CPU stretches in sections of their own, both in the
	/// "wait" group: "wait batching" (building the sprite batches; a batch that fills up
	/// early is drawn in a "sprites" section of its own) and "wait imgui" (building the
	/// dev UI). They read about 0 when the GPU is the bottleneck. A slow render thread
	/// (a Debug build) can still inflate the other sections a little.
	///
	/// Spans measure a stretch inside a section instead: BeginSpan / EndSpan put a
	/// timestamp before and after it, and its time becomes a section of its own, marked
	/// `within` and listed right after the section it's inside. The compute pass opens
	/// one per dispatch label (ComputeDispatch::Label): "compute <label>", inside "compute".
	class GpuProfiler
	{
	public:
		/// @brief One phase of the frame.
		struct Section
		{
			/// @brief "group name", e.g. "composite horde" or "post bloom.shader".
			/// Stamps sharing a label in one frame are summed into one section.
			String label;
			/// @brief Average GPU time per frame, in ms. A frame the section was missing
			/// from counts 0, so it reads what the section costs on average.
			float ms = 0.f;
			/// @brief True for a span (BeginSpan): its time is already counted in the
			/// section before it (e.g. "compute air" in "compute"), so leave it out of a
			/// sum of sections.
			bool within = false;
		};
		/// @brief Averages over the last half second of collected frames.
		struct Profile
		{
			/// @brief In frame order.
			std::vector<Section> sections;
			/// @brief GPU time from a frame's first stamp to its last.
			float frameMs = 0.f;
			/// @brief GPU time from one frame's first stamp to the next one's: the GPU's
			/// frame period. (frameMs - the "wait" sections) / intervalMs is how busy the
			/// GPU is.
			float intervalMs = 0.f;
			/// @brief Frames averaged (0 = nothing measured yet).
			int frames = 0;
			/// @brief False when the driver has no timestamp counter.
			bool supported = true;
		};

		/// @brief Open a frame: read back the oldest frame's results, then stamp the start.
		void BeginFrame();
		/// @brief Close the section labelled `group` (+ " " + `name` when given).
		void Stamp(const char* group, const String& name = String());
		/// @brief Open a span labelled `group` + " " + `name` (closing the open one), measured
		/// from now to EndSpan. When a span with that label is open, it goes on instead, so
		/// consecutive dispatches of one label cost one pair of timestamps. Spans sharing a
		/// label in one frame are summed. Ignored outside BeginFrame / EndFrame. Its queries
		/// are made on the first span: a frame without one costs nothing more.
		void BeginSpan(const char* group, const String& name);
		/// @brief Close the open span, if any (cheap when none is open).
		void EndSpan() { if (m_spanOpen) CloseSpan(); }
		/// @brief Close the frame (and an open span). Its results are read back a few frames later.
		void EndFrame();
		const Profile& GetProfile() const { return m_profile; }

	private:
		static constexpr int kFrames = 6;  //frames in flight before a frame's queries are reused
		static constexpr int kStamps = 128; //stamps per frame, the extra ones are ignored
		static constexpr int kSpans = 32;   //spans per frame, the extra ones are ignored
		struct Frame
		{
			GLuint queries[kStamps] = {};
			String labels[kStamps];
			int count = 0;
			bool pending = false;
			//Spans: a begin and an end timestamp each, made on the frame's first span.
			GLuint spanQueries[kSpans * 2] = {};
			String spanLabels[kSpans];
			int spanAnchors[kSpans] = {}; //the stamp that closes the section the span is in
			int spanCount = 0;
		};
		struct Accum
		{
			String label;
			double ms = 0.;
			bool within = false;
		};
		void Init();
		void CloseSpan();
		void Add(const String& label, double ms, bool within, size_t& next);
		void Collect(Frame& frame);
		void Publish();

		Frame m_frames[kFrames];
		int m_current = -1;
		bool m_init = false;
		bool m_open = false;     //between BeginFrame and EndFrame
		bool m_spanOpen = false;
		GLuint64 m_lastStart = 0;
		std::vector<Accum> m_accum;
		double m_frameMs = 0.;
		double m_intervalMs = 0.;
		int m_intervals = 0;
		int m_collected = 0;
		Clock m_window;
		Profile m_profile;
	};
}
