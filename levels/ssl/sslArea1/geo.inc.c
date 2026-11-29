#include "src/game/envfx_snow.h"

const GeoLayout sslArea1_geo[] = {
	GEO_NODE_START(),
	GEO_OPEN_NODE(),
		GEO_DISPLAY_LIST(LAYER_OPAQUE, sslArea1_lvl_geo_mesh_layer_1),
		GEO_DISPLAY_LIST(LAYER_ALPHA, sslArea1_lvl_geo_mesh_layer_4),
		GEO_DISPLAY_LIST(LAYER_ALPHA, sslArea1_final_revert_mesh_layer_4),
		GEO_DISPLAY_LIST(LAYER_TRANSPARENT, sslArea1_lvl_geo_mesh_layer_5),
		GEO_DISPLAY_LIST(LAYER_TRANSPARENT, sslArea1_final_revert_mesh_layer_5),
		GEO_DISPLAY_LIST(LAYER_OPAQUE, sslArea1_final_revert_mesh_layer_1),
	GEO_CLOSE_NODE(),
	GEO_END(),
};
