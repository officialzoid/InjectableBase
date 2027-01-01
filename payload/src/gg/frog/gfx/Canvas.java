package gg.frog.gfx;

import com.mojang.blaze3d.pipeline.PipelineCache;
import com.mojang.blaze3d.systems.RenderSystem;
import com.mojang.renderpearl.api.GpuFormat;
import com.mojang.renderpearl.api.buffers.GpuBuffer;
import com.mojang.renderpearl.api.commands.RenderPass;
import com.mojang.renderpearl.api.pipeline.BlendFunction;
import com.mojang.renderpearl.api.pipeline.ColorTargetState;
import com.mojang.renderpearl.api.pipeline.CompiledRenderPipeline;
import com.mojang.renderpearl.api.pipeline.PrimitiveTopology;
import com.mojang.renderpearl.api.pipeline.RenderPipeline;
import com.mojang.renderpearl.api.pipeline.ShaderSource;
import com.mojang.renderpearl.api.pipeline.ShaderType;
import com.mojang.renderpearl.api.textures.FilterMode;
import com.mojang.renderpearl.api.textures.GpuTextureView;
import com.mojang.renderpearl.api.vertex.VertexFormat;
import java.nio.ByteBuffer;
import java.util.Optional;
import java.util.OptionalDouble;
import net.minecraft.client.renderer.BindGroupLayouts;
import net.minecraft.resources.Identifier;
import org.lwjgl.system.MemoryUtil;

public final class Canvas {
    private static final int STRIDE = 44;
    private static final int VERTICES = 6;
    private static final int MAX_SHAPES = 4096;
    private static final int[] CORNERS = {0, 0, 1, 0, 1, 1, 1, 1, 0, 1, 0, 0};

    private static final String VERTEX_SHADER = """
            #version 330
            #extension GL_ARB_separate_shader_objects : require

            layout(location = 0) in vec2 Position;
            layout(location = 1) in vec2 Local;
            layout(location = 2) in vec2 Extent;
            layout(location = 3) in vec3 Style;
            layout(location = 4) in vec4 Fill;
            layout(location = 5) in vec4 Border;

            layout(location = 0) out vec2 local;
            layout(location = 1) out vec2 extent;
            layout(location = 2) out vec3 style;
            layout(location = 3) out vec4 fill;
            layout(location = 4) out vec4 border;

            void main() {
                local = Local;
                extent = Extent;
                style = Style;
                fill = Fill;
                border = Border;
                gl_Position = vec4(Position, 0.0, 1.0);
            }
            """;

    private static final String FRAGMENT_SHADER = """
            #version 330
            #extension GL_ARB_separate_shader_objects : require

            layout(location = 0) in vec2 local;
            layout(location = 1) in vec2 extent;
            layout(location = 2) in vec3 style;
            layout(location = 3) in vec4 fill;
            layout(location = 4) in vec4 border;

            layout(location = 0) out vec4 fragColor;

            uniform sampler2D Sampler0;

            void main() {
                if (style.z < 0.5) {
                    float alpha = fill.a * texture(Sampler0, local).r;
                    fragColor = vec4(fill.rgb * alpha, alpha);
                    return;
                }

                float radius = min(style.x, min(extent.x, extent.y));
                vec2 d = abs(local) - extent + radius;
                vec2 q = max(d, 0.0);
                float corner = pow(pow(q.x, style.z) + pow(q.y, style.z), 1.0 / style.z);
                float dist = corner + min(max(d.x, d.y), 0.0) - radius;

                vec4 color = vec4(fill.rgb * fill.a, fill.a);
                if (style.y > 0.0) {
                    vec4 edge = vec4(border.rgb * border.a, border.a) + color * (1.0 - border.a);
                    color = mix(color, edge, clamp(dist + style.y + 0.5, 0.0, 1.0));
                }
                fragColor = color * clamp(0.5 - dist, 0.0, 1.0);
            }
            """;

    private static final VertexFormat FORMAT = VertexFormat.builder(0)
            .addAttribute("Position", GpuFormat.RG32_FLOAT)
            .addAttribute("Local", GpuFormat.RG32_FLOAT)
            .addAttribute("Extent", GpuFormat.RG32_FLOAT)
            .addAttribute("Style", GpuFormat.RGB32_FLOAT)
            .addAttribute("Fill", GpuFormat.RGBA8_UNORM)
            .addAttribute("Border", GpuFormat.RGBA8_UNORM)
            .build();

    private static final Identifier SHADER = Identifier.fromNamespaceAndPath("frog", "shape");

    private static final RenderPipeline PIPELINE = RenderPipeline.builder()
            .withLocation(SHADER)
            .withVertexShader(SHADER)
            .withFragmentShader(SHADER)
            .withVertexBinding(0, FORMAT)
            .withBindGroupLayout(BindGroupLayouts.SAMPLER0)
            .withPrimitiveTopology(PrimitiveTopology.TRIANGLES)
            .withColorTargetState(new ColorTargetState(BlendFunction.TRANSLUCENT_PREMULTIPLIED_ALPHA))
            .withCull(false)
            .build();

    private final PipelineCache pipelines = new PipelineCache(RenderSystem.getDevice(), new Shaders());
    private final ByteBuffer vertices = MemoryUtil.memAlloc(MAX_SHAPES * VERTICES * STRIDE);
    private final Font font = new Font("/assets/intervar.ttf");
    private float clipTop = -Float.MAX_VALUE;
    private float clipBottom = Float.MAX_VALUE;
    private int width;
    private int height;

    Canvas() {}

    public int width() {
        return width;
    }

    public int height() {
        return height;
    }

    public void rect(float x, float y, float w, float h, int color) {
        rect(x, y, w, h, color, 0.0f, 2.0f, 0.0f, 0);
    }

    public void rect(float x, float y, float w, float h, int color, float radius) {
        rect(x, y, w, h, color, radius, 2.0f, 0.0f, 0);
    }

    public void rect(float x, float y, float w, float h, int color,
                     float radius, float power, float borderWidth, int borderColor) {
        float halfW = w * 0.5f;
        float halfH = h * 0.5f;
        float outerW = halfW + 1.0f;
        float outerH = halfH + 1.0f;
        quad(x - 1.0f, y - 1.0f, x + w + 1.0f, y + h + 1.0f,
                -outerW, -outerH, outerW, outerH,
                halfW, halfH, radius, borderWidth, Math.max(power, 1.0f), color, borderColor);
    }

    public void text(String text, float x, float y, int size, int color) {
        float pen = x;
        float baseline = Math.round(y + font.ascender(size));

        for (int i = 0; i < text.length(); i += Character.charCount(text.codePointAt(i))) {
            Font.Glyph glyph = font.glyph(text.codePointAt(i), size);
            if (glyph.width() > 0) {
                float left = Math.round(pen) + glyph.left();
                float top = baseline - glyph.top();
                quad(left, top, left + glyph.width(), top + glyph.height(),
                        glyph.u0(), glyph.v0(), glyph.u1(), glyph.v1(),
                        0.0f, 0.0f, 0.0f, 0.0f, 0.0f, color, 0);
            }
            pen += glyph.advance();
        }
    }

    public float textWidth(String text, int size) {
        float total = 0.0f;
        for (int i = 0; i < text.length(); i += Character.charCount(text.codePointAt(i))) {
            total += font.glyph(text.codePointAt(i), size).advance();
        }
        return total;
    }

    public void clip(float top, float bottom) {
        clipTop = top;
        clipBottom = bottom;
    }

    public void unclip() {
        clip(-Float.MAX_VALUE, Float.MAX_VALUE);
    }

    public float lineHeight(int size) {
        return font.lineHeight(size);
    }

    public void circle(float centerX, float centerY, float radius, int color) {
        rect(centerX - radius, centerY - radius, radius * 2.0f, radius * 2.0f, color, radius);
    }

    void begin(int width, int height) {
        this.width = width;
        this.height = height;
        vertices.clear();
    }

    void flush(GpuTextureView target) {
        if (vertices.position() == 0) return;
        vertices.flip();
        int count = vertices.limit() / STRIDE;
        GpuBuffer buffer = RenderSystem.getDevice().createBuffer(() -> "frog shapes", GpuBuffer.USAGE_VERTEX, vertices);

        try (RenderPass pass = RenderSystem.getDevice()
                .createCommandEncoder()
                .createRenderPass(() -> "frog", target, Optional.empty(), null, OptionalDouble.empty())) {
            CompiledRenderPipeline pipeline = pipelines.get(PIPELINE);
            if (pipeline == null) throw new IllegalStateException("Shape pipeline failed to compile");
            pass.setPipeline(pipeline);
            pass.setUniform("Sampler0", font.view(), RenderSystem.getSamplerCache().getClampToEdge(FilterMode.NEAREST));
            pass.setVertexBuffer(0, buffer.slice());
            pass.draw(count, 1, 0, 0);
        } finally {
            RenderSystem.queueFencedTask(buffer::close);
        }
    }

    private void quad(float x0, float y0, float x1, float y1,
                      float u0, float v0, float u1, float v1,
                      float extentW, float extentH, float radius, float borderWidth, float power,
                      int color, int borderColor) {
        float clippedTop = Math.max(y0, clipTop);
        float clippedBottom = Math.min(y1, clipBottom);
        if (vertices.remaining() < VERTICES * STRIDE || clippedTop >= clippedBottom) return;
        float span = (v1 - v0) / (y1 - y0);
        v1 = v0 + (clippedBottom - y0) * span;
        v0 += (clippedTop - y0) * span;
        y0 = clippedTop;
        y1 = clippedBottom;

        for (int i = 0; i < CORNERS.length; i += 2) {
            boolean right = CORNERS[i] == 1;
            boolean bottom = CORNERS[i + 1] == 1;
            vertices.putFloat((right ? x1 : x0) / width * 2.0f - 1.0f);
            vertices.putFloat(1.0f - (bottom ? y1 : y0) / height * 2.0f);
            vertices.putFloat(right ? u1 : u0).putFloat(bottom ? v1 : v0);
            vertices.putFloat(extentW).putFloat(extentH);
            vertices.putFloat(radius).putFloat(borderWidth).putFloat(power);
            color(color);
            color(borderColor);
        }
    }

    private void color(int argb) {
        vertices.put((byte) (argb >> 16)).put((byte) (argb >> 8)).put((byte) argb).put((byte) (argb >>> 24));
    }

    private static final class Shaders implements ShaderSource {
        @Override
        public String getShader(Identifier id, ShaderType type) {
            return type == ShaderType.VERTEX ? VERTEX_SHADER : FRAGMENT_SHADER;
        }

        @Override
        public ShaderSource.CachedIncludeSource getInclude(Identifier id) {
            return null;
        }

        @Override
        public void close() {}
    }
}
