#include "src/game/envfx_snow.h"

const GeoLayout DDDArea2_geo[] = {
	GEO_NODE_START(),
	GEO_OPEN_NODE(),
		GEO_DISPLAY_LIST(LAYER_ALPHA, DDDArea2_DDDArea2_mesh_layer_4_with_revert),
		GEO_DISPLAY_LIST(LAYER_OPAQUE, DDDArea2_DDDArea2_mesh_layer_1_with_revert),
		GEO_DISPLAY_LIST(LAYER_TRANSPARENT_INTER, DDDArea2_DDDArea2_mesh_layer_7_with_revert),
		GEO_DISPLAY_LIST(LAYER_TRANSPARENT, DDDArea2_DDDArea2_mesh_layer_5_with_revert),
	GEO_CLOSE_NODE(),
	GEO_END(),
};
