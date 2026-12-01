#include "src/game/envfx_snow.h"

const GeoLayout BOB_geo[] = {
	GEO_NODE_START(),
	GEO_OPEN_NODE(),
		GEO_DISPLAY_LIST(LAYER_OPAQUE, BOB_BOB_bob_seg7_level_mesh_layer_1_with_revert_mesh_mesh_layer_1),
		GEO_DISPLAY_LIST(LAYER_TRANSPARENT, BOB_BOB_bob_seg7_level_mesh_layer_1_with_revert_mesh_mesh_layer_5),
		GEO_DISPLAY_LIST(LAYER_TRANSPARENT, BOB_final_revert_mesh_layer_5),
		GEO_DISPLAY_LIST(LAYER_ALPHA, BOB_BOB_bob_seg7_level_mesh_layer_1_with_revert_mesh_mesh_layer_4),
		GEO_DISPLAY_LIST(LAYER_ALPHA, BOB_final_revert_mesh_layer_4),
		GEO_DISPLAY_LIST(LAYER_OPAQUE, BOB_final_revert_mesh_layer_1),
	GEO_CLOSE_NODE(),
	GEO_END(),
};
