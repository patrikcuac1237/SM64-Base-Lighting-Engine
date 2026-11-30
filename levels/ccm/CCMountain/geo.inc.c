#include "src/game/envfx_snow.h"

const GeoLayout CCMountain_geo[] = {
	GEO_NODE_START(),
	GEO_OPEN_NODE(),
		GEO_DISPLAY_LIST(LAYER_OPAQUE, CCMountain_skinned_001_mesh_layer_1),
		GEO_DISPLAY_LIST(LAYER_TRANSPARENT_INTER, CCMountain_skinned_001_mesh_layer_7),
		GEO_DISPLAY_LIST(LAYER_TRANSPARENT_INTER, CCMountain_final_revert_mesh_layer_7),
		GEO_DISPLAY_LIST(LAYER_ALPHA, CCMountain_skinned_001_mesh_layer_4),
		GEO_DISPLAY_LIST(LAYER_ALPHA, CCMountain_final_revert_mesh_layer_4),
		GEO_DISPLAY_LIST(LAYER_TRANSPARENT, CCMountain_skinned_001_mesh_layer_5),
		GEO_DISPLAY_LIST(LAYER_TRANSPARENT, CCMountain_final_revert_mesh_layer_5),
		GEO_DISPLAY_LIST(LAYER_OPAQUE, CCMountain_final_revert_mesh_layer_1),
	GEO_CLOSE_NODE(),
	GEO_END(),
};
