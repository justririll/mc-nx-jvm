package org.lwjgl.opengl;

public final class ContextCapabilities {
    public final boolean OpenGL13;
    public final boolean GL_ARB_fragment_program, GL_ARB_fragment_shader, GL_ARB_framebuffer_object;
    public final boolean GL_ARB_matrix_palette, GL_ARB_multisample, GL_ARB_multitexture;
    public final boolean GL_ARB_occlusion_query, GL_ARB_pixel_buffer_object, GL_ARB_shader_objects;
    public final boolean GL_ARB_texture_cube_map, GL_ARB_texture_non_power_of_two;
    public final boolean GL_ARB_uniform_buffer_object, GL_ARB_vertex_blend, GL_ARB_vertex_buffer_object;
    public final boolean GL_ARB_vertex_program, GL_ARB_vertex_shader, GL_NV_fog_distance;

    ContextCapabilities(GLCapabilities caps) {
        OpenGL13 = caps.OpenGL13;
        GL_ARB_fragment_program = caps.GL_ARB_fragment_program;
        GL_ARB_fragment_shader = caps.GL_ARB_fragment_shader;
        GL_ARB_framebuffer_object = caps.GL_ARB_framebuffer_object;
        GL_ARB_matrix_palette = caps.GL_ARB_matrix_palette;
        GL_ARB_multisample = caps.GL_ARB_multisample;
        GL_ARB_multitexture = caps.GL_ARB_multitexture;
        GL_ARB_occlusion_query = caps.GL_ARB_occlusion_query;
        GL_ARB_pixel_buffer_object = caps.GL_ARB_pixel_buffer_object;
        GL_ARB_shader_objects = caps.GL_ARB_shader_objects;
        GL_ARB_texture_cube_map = caps.GL_ARB_texture_cube_map;
        GL_ARB_texture_non_power_of_two = caps.GL_ARB_texture_non_power_of_two;
        GL_ARB_uniform_buffer_object = caps.GL_ARB_uniform_buffer_object;
        GL_ARB_vertex_blend = caps.GL_ARB_vertex_blend;
        GL_ARB_vertex_buffer_object = caps.GL_ARB_vertex_buffer_object;
        GL_ARB_vertex_program = caps.GL_ARB_vertex_program;
        GL_ARB_vertex_shader = caps.GL_ARB_vertex_shader;
        GL_NV_fog_distance = caps.GL_NV_fog_distance;
    }
}
