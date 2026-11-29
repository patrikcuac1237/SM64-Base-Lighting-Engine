void scroll_gfx_mat_LLLArea2_f3dlite_material_010_layer1() {
	Gfx *mat = segmented_to_virtual(mat_LLLArea2_f3dlite_material_010_layer1);


	shift_s_down(mat, 13, PACK_TILESIZE(0, 4));
	shift_s_down(mat, 15, PACK_TILESIZE(0, 8));

};

void scroll_lll_level_geo_LLLArea2() {
	scroll_gfx_mat_LLLArea2_f3dlite_material_010_layer1();
};
