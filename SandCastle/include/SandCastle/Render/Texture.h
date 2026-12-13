#pragma once
#include <glad/glad.h>
#include "SandCastle/Core/Vec.h"
#include "SandCastle/Core/Serialization.h"
#include "SandCastle/Render/Rect.h"
#include "SandCastle/Render/TextureSettings.h"

namespace SandCastle
{

	class RenderTexture;
    class Assets;
    struct ComputeRuntime;
    /// @brief GPU texture wrapper. Loads from disk or memory, optionally keeps a
    /// CPU copy of the pixels (KeepData=true), and supports PBO-based streaming
    /// updates and per-region uploads. Pixel-per-unit (PPU) defines how many
    /// texels equal one world unit when rendering sprites from this texture.
    /// Its GL storage is RGBA8 (sized), so a compute dispatch can also write it in place
    /// (ComputeDispatch::Image with a Texture*, docs/RENDERING.md#textures-written-by-compute).
    class Texture
    {
    public:
        /// @brief Empty texture (zero-sized, no GL handle).
        Texture();
        /// @brief Copy-construct. Shares the source's GL texture id (no reupload,
        /// no new GL object) and deep-copies the CPU pixels when the source kept them.
        Texture(const Texture& texture);
        /// @brief Move-construct. Takes the source's GL id and CPU pixels; the source
        /// is left empty (no id, no pixels).
        Texture(Texture&& texture) noexcept;
        /// @brief Copy-assign, as the copy constructor; frees this texture's own pixels first.
        Texture& operator=(const Texture& texture);
        /// @brief Move-assign, as the move constructor; frees this texture's own pixels first.
        Texture& operator=(Texture&& texture) noexcept;
        /// @brief Frees the CPU pixels this object owns. Never touches the GL
        /// texture, which copies may share: call Destroy() for that.
        ~Texture();
        /// @brief Load from an image file on disk (PNG, JPG, etc. via stb_image).
        Texture(std::string path, TextureImportSettings importSettings = TextureImportSettings::defaultSettings);
        /// @brief Load from an in-memory encoded image buffer.
        Texture(unsigned char* buffer, int size, TextureImportSettings importSettings = TextureImportSettings::defaultSettings);
        /// @brief Creates a texture from another texture subregion, should probably be used through Renderer2D::CreateSubTexture
        /// To ensure thread safety with rendering thread
        Texture(const Texture* sourceTexture, const Rect region);

        /// @brief construct an empty RGBA8 texture you'll fill/update later (e.g., font atlas).
        Texture(int width, int height, TextureImportSettings importSettings = TextureImportSettings::defaultSettings);

        /// @brief Reload the texture from disk (used by Assets::HotReload).
        void Reload(std::string path, TextureImportSettings importSettings = TextureImportSettings::defaultSettings);

        /// @brief Free the underlying GL handle, PBOs and CPU pixels. The GL id is
        /// shared with every copy of this texture: their id is dead after this too.
        void Destroy();

        /// @brief Bind to a sampler slot for the next draw call. A pending upload from another
        /// context (UpdateRegion on the main thread) is waited for on the GPU (glWaitSync), not
        /// the CPU; see SetFenceWaitOnCpu.
        void Bind(uint32_t textureUnit = 0) const;
        /// @brief Override pixel-per-unit used when computing sprite world dimensions.
        void SetPixelPerUnit(float ppu);
        /// @brief Set GL wrap mode (Clamp / Repeat) for both axes.
        void SetWrapping(TextureWrapping wrapping);

        /// @brief OpenGL texture id.
        GLuint GetId() const;
        /// @brief Pixel size of the texture.
        Vec2i GetSize() const;
        float GetPixelPerUnit() const;

        /// @brief Toggle Pixel Buffer Object streaming for UpdateRegion (two PBOs used in turn).
        /// UpdateRegion turns it on by itself. The PBOs get storage sized to each region, not the texture.
        void SetPBOStreaming(bool enable);
        /// @brief Upload the rectangle (x, y, w, h) of the texture from RGBA8 pixels.
        /// Stages only the region's bytes (w * h * 4) in a PBO, so many small calls on a big
        /// texture cost about what their bytes do (plus a fence per call).
        /// @param rgba8 The region's first pixel (its row y, column x).
        /// @param srcRowPixels Pixels from one source row to the next: pass the bigger image's width
        /// to upload a sub-rect of it without repacking (point rgba8 at the sub-rect's first pixel).
        /// 0 (the default) means w: rows packed tightly. Less than w is an error.
        /// With mipmaps on, every call also regenerates the whole mip chain.
        void UpdateRegion(int x, int y, int w, int h, const void* rgba8, int srcRowPixels = 0);
        /// @brief How the render thread waits for an upload made on the main thread's context
        /// (UpdateRegion, creation) before it binds the texture (a sprite batch, a compute
        /// dispatch binding it: ComputeDispatch::Image / Sampler). Off (the default): on the GPU,
        /// glWaitSync, so the render thread queues the wait and goes on while the upload finishes;
        /// what it binds still sees the upload. On: the CPU blocks until the upload is done
        /// (glClientWaitSync), the behaviour before #72, kept for measuring the difference
        /// (Tests/src/WeakGpuBench.h). Any thread; read when a texture is bound.
        static void SetFenceWaitOnCpu(bool onCpu);
        /// @brief True when SetFenceWaitOnCpu(true) is in effect.
        static bool IsFenceWaitOnCpu();
        /// @brief Returns the CPU-side RGBA8 pixel buffer.
        /// Only valid when the texture was imported with keepData = true, nullptr otherwise.
        const unsigned char* GetPixels() const { return m_pixels; }

    private:
        friend Assets;
        void Copy(const Texture& texture);
        void Move(Texture& texture);
        void FreePixels();
        inline void LoadFromMemory(unsigned char* buffer, int size);
        inline void LoadFromFile(std::string paths);
        inline void Generate(TextureImportSettings importSettings);
        inline void SignalReady();
        //Blocks the CPU until the pending upload is done (Reload, Destroy, SetWrapping).
        void WaitIfPending() const;
        //Before a bind on the render thread: queues a GPU-side wait on the pending upload
        //(glWaitSync), or blocks like WaitIfPending under SetFenceWaitOnCpu(true).
        //Not inline: ComputeRuntime (a friend) calls it before a dispatch binds the texture.
        void WaitIfPendingOnGpu() const;
        inline void GenerateEmpty(TextureImportSettings importSettings);

        void Create1x1White();
      
        friend RenderTexture;
        friend ComputeRuntime;

        TextureImportSettings m_importSettings;
        float m_ppu = 1.f;
        Vec2i m_size;
        int m_nbChannels = 0;
        unsigned char* m_pixels = nullptr;
        GLuint m_id = 0;

        // ---- PBO state ----
        GLuint m_pbos[2] = { 0, 0 };
        int    m_currentPBO = 0;
        size_t m_pboSize = 0;
        bool   m_pboEnabled = false;
        mutable std::atomic<GLsync> m_pendingFence{ 0 };
    };
}