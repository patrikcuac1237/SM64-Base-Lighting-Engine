Vtx light_skybox_Cube_mesh_layer_1_vtx_0[8] = {
	{{ {9589, -6814, 7638}, 0, {368, 240}, {255, 255, 255, 255} }},
	{{ {-9589, -8630, 7638}, 0, {368, -16}, {255, 255, 255, 255} }},
	{{ {9589, 7722, 7638}, 0, {624, -16}, {255, 255, 255, 255} }},
	{{ {-9589, -8630, -7638}, 0, {368, -16}, {255, 255, 255, 255} }},
	{{ {9589, -6814, -7638}, 0, {368, 240}, {255, 255, 255, 255} }},
	{{ {9589, 7722, -7638}, 0, {624, -16}, {255, 255, 255, 255} }},
	{{ {-9589, 7722, 7638}, 0, {-16, 1008}, {255, 255, 255, 255} }},
	{{ {-9589, 7722, -7638}, 0, {-16, 1008}, {255, 255, 255, 255} }},
};

Gfx light_skybox_Cube_mesh_layer_1_tri_0[] = {
	gsSPVertex(light_skybox_Cube_mesh_layer_1_vtx_0 + 0, 8, 0),
	gsSP1Triangle(0, 1, 2, 0),
	gsSP1Triangle(0, 3, 1, 0),
	gsSP1Triangle(0, 4, 3, 0),
	gsSP1Triangle(2, 4, 0, 0),
	gsSP1Triangle(2, 5, 4, 0),
	gsSP1Triangle(6, 5, 2, 0),
	gsSP1Triangle(2, 1, 6, 0),
	gsSP1Triangle(1, 7, 6, 0),
	gsSP1Triangle(1, 3, 7, 0),
	gsSP1Triangle(5, 7, 3, 0),
	gsSP1Triangle(4, 5, 3, 0),
	gsSP1Triangle(6, 7, 5, 0),
	gsSPEndDisplayList(),
};


Gfx mat_light_skybox_f3dlite_material[] = {
	gsSPClearGeometryMode(G_LIGHTING | G_SHADE),
	gsDPPipeSync(),
	gsDPSetCombineLERP(0, 0, 0, PRIMITIVE, 0, 0, 0, PRIMITIVE, 0, 0, 0, PRIMITIVE, 0, 0, 0, PRIMITIVE),
	gsDPSetAlphaDither(G_AD_NOISE),
	gsDPSetAlphaCompare(G_AC_THRESHOLD),
	gsSPTexture(65535, 65535, 0, 0, 1),
	gsDPSetPrimColor(0, 0, 255, 255, 255, 255),
	gsSPEndDisplayList(),
};

Gfx mat_revert_light_skybox_f3dlite_material[] = {
	gsSPSetGeometryMode(G_LIGHTING | G_SHADE),
	gsDPPipeSync(),
	gsDPSetAlphaDither(G_AD_DISABLE),
	gsDPSetAlphaCompare(G_AC_NONE),
	gsSPEndDisplayList(),
};

Gfx light_skybox_Cube_mesh_layer_1_with_revert[] = {
	gsSPDisplayList(mat_light_skybox_f3dlite_material),
	gsSPDisplayList(light_skybox_Cube_mesh_layer_1_tri_0),
	gsSPDisplayList(mat_revert_light_skybox_f3dlite_material),
	gsDPPipeSync(),
	gsSPSetGeometryMode(G_LIGHTING),
	gsSPClearGeometryMode(G_TEXTURE_GEN),
	gsDPSetCombineLERP(0, 0, 0, SHADE, 0, 0, 0, ENVIRONMENT, 0, 0, 0, SHADE, 0, 0, 0, ENVIRONMENT),
	gsSPTexture(65535, 65535, 0, 0, 0),
	gsDPSetEnvColor(255, 255, 255, 255),
	gsDPSetAlphaCompare(G_AC_NONE),
	gsSPEndDisplayList(),
};

