package gg.frog.gfx;

import com.mojang.blaze3d.systems.RenderSystem;
import com.mojang.renderpearl.api.GpuFormat;
import com.mojang.renderpearl.api.textures.GpuTexture;
import com.mojang.renderpearl.api.textures.GpuTextureView;
import java.io.IOException;
import java.io.InputStream;
import java.io.UncheckedIOException;
import java.nio.ByteBuffer;
import java.util.HashMap;
import java.util.Map;
import net.minecraft.client.gui.font.providers.FreeTypeUtil;
import org.lwjgl.PointerBuffer;
import org.lwjgl.system.MemoryStack;
import org.lwjgl.system.MemoryUtil;
import org.lwjgl.util.freetype.FT_Bitmap;
import org.lwjgl.util.freetype.FT_Face;
import org.lwjgl.util.freetype.FT_GlyphSlot;
import org.lwjgl.util.freetype.FreeType;

final class Font {
    private static final int ATLAS_SIZE = 1024;

    record Glyph(float u0, float v0, float u1, float v1,
                 int width, int height, int left, int top, float advance) {}

    private final FT_Face face;
    private final GpuTexture atlas;
    private final GpuTextureView view;
    private final Map<Long, Glyph> glyphs = new HashMap<>();
    private int penX;
    private int penY;
    private int rowHeight;
    private int size;

    Font(String resource) {
        face = load(resource);
        atlas = RenderSystem.getDevice().createTexture(() -> "frog glyphs",
                GpuTexture.USAGE_COPY_DST | GpuTexture.USAGE_TEXTURE_BINDING,
                GpuFormat.R8_UNORM, ATLAS_SIZE, ATLAS_SIZE, 1, 1);
        view = RenderSystem.getDevice().createTextureView(atlas);
    }

    GpuTextureView view() {
        return view;
    }

    float ascender(int size) {
        select(size);
        return face.size().metrics().ascender() / 64.0f;
    }

    float lineHeight(int size) {
        select(size);
        return face.size().metrics().height() / 64.0f;
    }

    Glyph glyph(int codepoint, int size) {
        long key = (long) size << 32 | codepoint;
        Glyph glyph = glyphs.get(key);
        if (glyph == null) {
            glyph = rasterize(codepoint, size);
            glyphs.put(key, glyph);
        }
        return glyph;
    }

    private Glyph rasterize(int codepoint, int size) {
        select(size);
        if (FreeType.FT_Load_Char(face, codepoint, FreeType.FT_LOAD_RENDER) != 0) {
            return new Glyph(0, 0, 0, 0, 0, 0, 0, 0, 0);
        }

        FT_GlyphSlot slot = face.glyph();
        FT_Bitmap bitmap = slot.bitmap();
        int width = bitmap.width();
        int height = bitmap.rows();
        float advance = slot.advance().x() / 64.0f;

        if (penX + width > ATLAS_SIZE) {
            penX = 0;
            penY += rowHeight + 1;
            rowHeight = 0;
        }
        if (width == 0 || height == 0 || penY + height > ATLAS_SIZE) {
            return new Glyph(0, 0, 0, 0, 0, 0, 0, 0, advance);
        }

        upload(bitmap, width, height);
        Glyph glyph = new Glyph(
                (float) penX / ATLAS_SIZE, (float) penY / ATLAS_SIZE,
                (float) (penX + width) / ATLAS_SIZE, (float) (penY + height) / ATLAS_SIZE,
                width, height, slot.bitmap_left(), slot.bitmap_top(), advance);
        penX += width + 1;
        rowHeight = Math.max(rowHeight, height);
        return glyph;
    }

    private void upload(FT_Bitmap bitmap, int width, int height) {
        int pitch = bitmap.pitch();
        ByteBuffer source = bitmap.buffer(pitch * height);
        ByteBuffer pixels = MemoryUtil.memAlloc(width * height);
        try {
            for (int row = 0; row < height; row++) {
                MemoryUtil.memCopy(
                        MemoryUtil.memAddress(source) + (long) row * pitch,
                        MemoryUtil.memAddress(pixels) + (long) row * width,
                        width);
            }
            RenderSystem.getDevice().createCommandEncoder()
                    .writeToTexture(atlas, pixels, 0, 0, penX, penY, width, height);
        } finally {
            MemoryUtil.memFree(pixels);
        }
    }

    private void select(int size) {
        if (this.size == size) return;
        FreeTypeUtil.assertError(FreeType.FT_Set_Pixel_Sizes(face, 0, size), "Setting font size");
        this.size = size;
    }

    private static FT_Face load(String resource) {
        try (InputStream in = Font.class.getResourceAsStream(resource)) {
            if (in == null) throw new IllegalStateException("Missing font " + resource);
            byte[] bytes = in.readAllBytes();
            ByteBuffer data = MemoryUtil.memAlloc(bytes.length).put(bytes).flip();

            synchronized (FreeTypeUtil.LIBRARY_LOCK) {
                try (MemoryStack stack = MemoryStack.stackPush()) {
                    PointerBuffer pointer = stack.mallocPointer(1);
                    FreeTypeUtil.assertError(
                            FreeType.FT_New_Memory_Face(FreeTypeUtil.getLibrary(), data, 0, pointer),
                            "Loading font");
                    return FT_Face.create(pointer.get(0));
                }
            }
        } catch (IOException error) {
            throw new UncheckedIOException(error);
        }
    }
}
