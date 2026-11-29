#include "src/game/envfx_snow.h"

const GeoLayout exclamation_box_geo[] = {
	GEO_NODE_START(),
	GEO_OPEN_NODE(),
		GEO_CULLING_RADIUS(300),
		GEO_OPEN_NODE(),
			GEO_SHADOW(11, 180, 70),
			GEO_OPEN_NODE(),
				GEO_ASM(1, geo_apply_primitive_color),
				GEO_DISPLAY_LIST(LAYER_OPAQUE, exclamation_box_000_displaylist_mesh_layer_1_with_revert),
				GEO_DISPLAY_LIST(LAYER_TRANSPARENT_INTER, exclamation_box_000_displaylist_mesh_layer_7_with_revert),
			GEO_CLOSE_NODE(),
		GEO_CLOSE_NODE(),
	GEO_CLOSE_NODE(),
	GEO_END(),
};
