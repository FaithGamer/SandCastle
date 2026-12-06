#pragma once

#include <SandCastle/SandCastle.h>
#include <cmath>
#include <vector>

// Item #52: the GPU compute core (Compute.h). Run it: in main.cpp, call ComputeTest().
//
// compute_test.comp runs over a 20 x 12 grid (not a multiple of its 8 x 8 work groups):
//   out[i]       = in[i] * 2 + step         (buffer -> buffer)
//   texOut(x, y) = (x, y, step, source(x, y)) (image write, sampler read of an uploaded texture)
// Every frame the test dispatches it with the frame's step and reads back the output buffer
// and texture, tagged with that step. It checks:
// - the shader loaded from the asset folder, compiled, with its 8 x 8 x 1 local size;
// - every readback that arrives holds exactly what its tag's dispatch wrote (buffer and texture,
//   whole uploads and a region upload, rows bottom first);
// - tags only grow, readbacks come 1 to 8 passes late, never stall the frame;
// - a snapshot stays the same through the frame, read from a job too;
// - 30 frames without a camera (frames the renderer doesn't draw) still run the dispatches and
//   bring their readbacks: compute is never dropped;
// - a destroyed buffer's readbacks stop and its handle resets;
// - #56: the main dispatch is labelled "grid" and a second sim, two dispatches labelled "grid b"
//   (into buffers of their own), runs after it: in dev builds with ImGui on, the GPU profile
//   (read in OnImGui) lists "compute" (the whole pass), then "compute grid" and "compute grid b",
//   both marked `within`, with times that fit inside "compute". Pressing F1 (ImGui off) skips it.
// Then it logs PASS/FAIL and closes by itself (see logfile.txt).

namespace ComputeTests
{
	static int passed = 0;
	static int failed = 0;

	inline void Check(bool condition, const char* name)
	{
		if (condition)
		{
			passed++;
			LOG_INFO("PASS: {0}", name);
		}
		else
		{
			failed++;
			LOG_ERROR("FAIL: {0}", name);
		}
	}

	struct ComputeTestSys : public SandCastle::System
	{
		static constexpr uint32_t W = 20;
		static constexpr uint32_t H = 12;
		static constexpr uint32_t N = W * H;
		static constexpr int kSteps = 120;
		static constexpr int kNoCameraFrom = 40;
		static constexpr int kNoCameraTo = 70;
		//The region upload: 3 x 2 texels at (4, 2), values 5000 + its own index (bottom row first).
		static constexpr uint32_t RX = 4, RY = 2, RW = 3, RH = 2;

		SandCastle::ComputeShader* shader = nullptr;
		SandCastle::ComputeBuffer input, output, temp;
		SandCastle::ComputeTexture source, texOut;
		SandCastle::ComputeBuffer outB;
		SandCastle::ComputeTexture texB;
		//#56: what OnImGui saw of the GPU profile.
		int profilesSeen = 0;
		bool labelsListed = false;
		bool labelsWithin = true;
		bool labelsInOrder = true;
		bool labelsFit = true;
		uint32_t tempId = 0;
		int step = 0;
		int frame = 0;
		double tail = 0.;

		uint64_t lastBufferTag = 0;
		uint64_t lastTextureTag = 0;
		int buffersChecked = 0;
		int texturesChecked = 0;
		bool buffersRight = true;
		bool texturesRight = true;
		bool tagsGrow = true;
		bool lagRight = true;
		bool snapshotStable = true;
		bool jobReadRight = true;
		int tagsWithoutCamera = 0;
		bool tempReadRight = false;
		bool tempGone = false;

		SandCastle::Camera* camera = nullptr;
		const SandCastle::ComputeReadback* heldBuffer = nullptr;
		uint64_t heldTag = 0;
		float heldFirst = 0.f;

		int GetUsedMethod() override { return Updt | LateUpdt | ImGui; }

		static float SourceAt(uint32_t x, uint32_t y)
		{
			if (x >= RX && x < RX + RW && y >= RY && y < RY + RH)
				return 5000.f + (float)((y - RY) * RW + (x - RX));
			return 1000.f + (float)(y * W + x);
		}

		void Start() override
		{
			using namespace SandCastle;
			Check(Assets::HasComputeShader("compute_test.comp"), "the .comp asset was loaded");
			shader = Assets::Get<ComputeShader>("compute_test.comp");
			Check(shader->IsCompiled(), "the compute shader compiled");
			Vec3u local = shader->GetLocalSize();
			Check(local.x == 8 && local.y == 8 && local.z == 1, "its local size is read from the GLSL (8 x 8 x 1)");

			input = Compute::CreateBuffer(N * sizeof(float), "test input");
			output = Compute::CreateBuffer(N * sizeof(float), "test output");
			source = Compute::CreateTexture(W, H, ComputeFormat::R32F, "test source");
			texOut = Compute::CreateTexture(W, H, ComputeFormat::RGBA32F, "test out");
			outB = Compute::CreateBuffer(N * sizeof(float), "test out b");
			texB = Compute::CreateTexture(W, H, ComputeFormat::RGBA32F, "test out b");
			Check(input.IsValid() && output.IsValid() && source.IsValid() && texOut.IsValid(), "handles are made at once");
			Check(Compute::GetBufferSize(output) == N * sizeof(float), "a buffer knows its size");
			Vec2u texSize = Compute::GetTextureSize(texOut);
			Check(texSize.x == W && texSize.y == H, "a texture knows its size");
			Check(Compute::TexelBytes(ComputeFormat::RGBA32F) == 16 && Compute::TexelBytes(ComputeFormat::RG16F) == 8,
				"texel sizes are the client type's");

			//Uploads, recorded right after the creations: they run in queue order.
			std::vector<float> values(N);
			for (uint32_t i = 0; i < N; i++)
				values[i] = (float)i;
			Compute::WriteBuffer(input, values.data(), values.size() * sizeof(float));
			std::vector<float> src(N);
			for (uint32_t i = 0; i < N; i++)
				src[i] = 1000.f + (float)i;
			Compute::WriteTexture(source, src.data());
			float region[RW * RH];
			for (uint32_t i = 0; i < RW * RH; i++)
				region[i] = 5000.f + (float)i;
			Compute::WriteTexture(source, region, RX, RY, RW, RH);
			camera = Camera::main;
		}

		void Update() override
		{
			using namespace SandCastle;
			frame++;
			CheckReadbacks();

			if (step < kSteps)
			{
				step++;
				//Frames the renderer doesn't draw: compute still runs.
				if (step == kNoCameraFrom)
					Camera::main = nullptr;
				if (step == kNoCameraTo)
					Camera::main = camera;

				Compute::Dispatch(ComputeDispatch(shader).Threads(W, H)
					.Buffer(0, input).Buffer(1, output)
					.Image(0, texOut, ComputeAccess::Write).Sampler(1, source)
					.Set("uStep", step).Set("uSize", Vec2i((int)W, (int)H)).Label("grid"));
				//#56: a second sim, two consecutive dispatches of one label (one span).
				for (int i = 0; i < 2; i++)
				{
					Compute::Dispatch(ComputeDispatch(shader).Threads(W, H)
						.Buffer(0, input).Buffer(1, outB)
						.Image(0, texB, ComputeAccess::Write).Sampler(1, source)
						.Set("uStep", step).Set("uSize", Vec2i((int)W, (int)H)).Label("grid b"));
				}
				Compute::ReadBuffer(output, (uint64_t)step);
				Compute::ReadTexture(texOut, (uint64_t)step);

				if (step == 10)
				{
					temp = Compute::CreateBuffer(4 * sizeof(float), "test temp");
					tempId = temp.id;
					float four[4] = { 1.f, 2.f, 3.f, 4.f };
					Compute::WriteBuffer(temp, four, sizeof(four));
					Compute::ReadBuffer(temp, 77, sizeof(float), 2 * sizeof(float));
				}
				if (step == 30)
				{
					const ComputeReadback* rb = Compute::GetReadback(temp);
					tempReadRight = rb && rb->tag == 77 && rb->bytes == 2 * sizeof(float)
						&& rb->As<float>()[0] == 2.f && rb->As<float>()[1] == 3.f;
					Compute::ReadBuffer(temp, 78); //in flight when it's destroyed
					Compute::Destroy(temp);
					tempGone = !temp.IsValid();
				}
				if (step == 32)
					tempGone = tempGone && Compute::GetReadback(ComputeBuffer{ tempId }) == nullptr;
				return;
			}

			//All recorded: wait for the last readbacks (2 s at most), then report.
			tail += Time::Delta();
			if (lastBufferTag < (uint64_t)kSteps || lastTextureTag < (uint64_t)kSteps)
			{
				if (tail < 2.0)
					return;
			}
			Report();
			Engine::Stop();
		}

		void LateUpdate() override
		{
			using namespace SandCastle;
			//The snapshot taken in Update is the same one, with the same data, at the end of the frame.
			const ComputeReadback* rb = Compute::GetReadback(output);
			if (heldBuffer && rb)
			{
				if (rb != heldBuffer || rb->tag != heldTag || rb->As<float>()[0] != heldFirst)
					snapshotStable = false;
				//And a job reads it whole.
				bool right = true;
				const ComputeReadback* held = heldBuffer;
				JobHandle job = Jobs::Run("compute test read", [held, &right]()
					{
						const float* v = held->As<float>();
						for (uint32_t i = 0; i < N; i++)
							if (v[i] != (float)i * 2.f + (float)held->tag)
								right = false;
					});
				job.Wait();
				if (!right)
					jobReadRight = false;
			}
		}

		//#56: the GPU profile (render thread, so here) lists one section per dispatch label.
		void OnImGui() override
		{
			using namespace SandCastle;
			const GpuProfiler::Profile& profile = Renderer2D::GetGpuProfile();
			if (!profile.supported || profile.frames == 0 || (step >= kNoCameraFrom && step <= kNoCameraTo + 10))
				return;
			int compute = -1, grid = -1, gridB = -1;
			for (int i = 0; i < (int)profile.sections.size(); i++)
			{
				const String& label = profile.sections[i].label;
				if (label == "compute")
					compute = i;
				else if (label == "compute grid")
					grid = i;
				else if (label == "compute grid b")
					gridB = i;
			}
			if (compute < 0 || grid < 0 || gridB < 0)
				return; //not in yet (the first half second)
			profilesSeen++;
			labelsListed = true;
			const auto& sections = profile.sections;
			if (sections[compute].within || !sections[grid].within || !sections[gridB].within)
				labelsWithin = false;
			if (!(compute < grid && grid < gridB))
				labelsInOrder = false;
			if (sections[grid].ms < 0.f || sections[gridB].ms < 0.f
				|| sections[grid].ms + sections[gridB].ms > sections[compute].ms * 1.01f + 0.001f)
			{
				labelsFit = false;
				LOG_WARN("Compute test: compute {0} ms, grid {1} ms, grid b {2} ms.", sections[compute].ms,
					sections[grid].ms, sections[gridB].ms);
			}
		}

		void CheckReadbacks()
		{
			using namespace SandCastle;
			const uint64_t now = Compute::GetFrame();
			heldBuffer = nullptr;
			if (const ComputeReadback* rb = Compute::GetReadback(output))
			{
				heldBuffer = rb;
				heldTag = rb->tag;
				heldFirst = rb->As<float>()[0];
				if (rb->tag != lastBufferTag)
				{
					if (rb->tag < lastBufferTag)
						tagsGrow = false;
					if (now - rb->frame < 1 || now - rb->frame > 8)
					{
						lagRight = false;
						LOG_WARN("Compute test: readback of pass {0} seen at pass {1}.", rb->frame, now);
					}
					if (Camera::main == nullptr)
						tagsWithoutCamera++;
					lastBufferTag = rb->tag;
					buffersChecked++;
					bool right = rb->bytes == N * sizeof(float) && rb->width == 0;
					const float* v = rb->As<float>();
					for (uint32_t i = 0; right && i < N; i++)
						right = v[i] == (float)i * 2.f + (float)rb->tag;
					if (!right)
					{
						buffersRight = false;
						LOG_ERROR("Compute test: buffer readback {0} is wrong (out[1] = {1}).", rb->tag, v[1]);
					}
				}
			}
			if (const ComputeReadback* rb = Compute::GetReadback(texOut))
			{
				if (rb->tag != lastTextureTag)
				{
					if (rb->tag < lastTextureTag)
						tagsGrow = false;
					lastTextureTag = rb->tag;
					texturesChecked++;
					bool right = rb->width == W && rb->height == H && rb->format == ComputeFormat::RGBA32F
						&& rb->bytes == N * 16;
					const float* t = rb->As<float>();
					for (uint32_t y = 0; right && y < H; y++)
					{
						for (uint32_t x = 0; right && x < W; x++)
						{
							const float* p = t + (y * W + x) * 4;
							right = p[0] == (float)x && p[1] == (float)y && p[2] == (float)rb->tag && p[3] == SourceAt(x, y);
							if (!right)
								LOG_ERROR("Compute test: texture readback {0} at ({1}, {2}) = ({3}, {4}, {5}, {6}).",
									rb->tag, x, y, p[0], p[1], p[2], p[3]);
						}
					}
					if (!right)
						texturesRight = false;
				}
			}
		}

		void Report()
		{
			using namespace SandCastle;
			LOG_INFO("Compute test: {0} buffer and {1} texture readbacks checked, last tags {2} / {3}, {4} without a camera.",
				buffersChecked, texturesChecked, lastBufferTag, lastTextureTag, tagsWithoutCamera);
			Check(buffersChecked > kSteps / 2, "buffer readbacks arrive (most frames)");
			Check(texturesChecked > kSteps / 2, "texture readbacks arrive (most frames)");
			Check(buffersRight, "every buffer readback holds its tag's dispatch (in * 2 + step)");
			Check(texturesRight, "every texture readback holds its tag's dispatch, uploads and region upload included");
			Check(tagsGrow, "readback tags only grow");
			Check(lagRight, "readbacks arrive 1 to 8 passes late");
			Check(lastBufferTag == (uint64_t)kSteps && lastTextureTag == (uint64_t)kSteps, "the last dispatch's readbacks arrive");
			Check(snapshotStable, "a snapshot stays the same through the frame");
			Check(jobReadRight, "a job reads a snapshot whole");
			Check(tagsWithoutCamera >= (kNoCameraTo - kNoCameraFrom) / 2, "frames not drawn still run compute and readbacks");
			Check(tempReadRight, "a range readback (offset, bytes) of a small buffer is right");
			Check(tempGone, "a destroyed buffer resets its handle and loses its snapshot");
			Check(Compute::ReadbacksInFlight() < 16, "readbacks don't pile up");
#if defined(SC_IMGUI) && !defined(SANDCASTLE_DISTRIB)
			//ImGui is on by default in dev builds (unless toggled off while the test ran).
			Check(labelsListed, "the GPU profile lists \"compute grid\" and \"compute grid b\" (#56)");
			Check(labelsWithin, "labelled sections are marked within, \"compute\" isn't");
			Check(labelsInOrder, "labelled sections follow \"compute\", in dispatch order");
			Check(labelsFit, "labelled sections' times fit inside \"compute\"");
			LOG_INFO("Compute test: GPU profile checked {0} times.", profilesSeen);
#endif
			LOG_INFO("--Compute test suite: {0} passed, {1} failed--", passed, failed);
		}
	};
}

inline void ComputeTest()
{
	using namespace SandCastle;
	using namespace ComputeTests;

	Engine::Init();
	LOG_INFO("--Compute test suite (#52, #56)--");
	Systems::Push<ComputeTestSys>();
	Engine::Launch();
}
