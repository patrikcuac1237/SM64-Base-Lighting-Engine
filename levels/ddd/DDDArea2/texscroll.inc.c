void scroll_gfx_mat_DDDArea2_f3dlite_material_002() {
	Gfx *mat = segmented_to_virtual(mat_DDDArea2_f3dlite_material_002);

	shift_s(mat, 14, PACK_TILESIZE(0, 2));

};

void scroll_gfx_mat_DDDArea2_f3dlite_material_031_layer5() {
	Gfx *mat = segmented_to_virtual(mat_DDDArea2_f3dlite_material_031_layer5);


	shift_t(mat, 16, PACK_TILESIZE(0, 3));
	shift_t(mat, 18, PACK_TILESIZE(0, 3));

};

void scroll_ddd_level_geo_DDDArea2() {
	scroll_gfx_mat_DDDArea2_f3dlite_material_002();
	scroll_gfx_mat_DDDArea2_f3dlite_material_031_layer5();
};
