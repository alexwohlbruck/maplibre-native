if(TARGET mbgl-vendor-draco)
    return()
endif()

# Draco's decoder, for Draco-compressed glTF in 3D tiles. The encoder, IO and tools are left out.
add_library(mbgl-vendor-draco STATIC)

target_sources(
    mbgl-vendor-draco PRIVATE
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/attributes/attribute_octahedron_transform.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/attributes/attribute_quantization_transform.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/attributes/attribute_transform.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/attributes/geometry_attribute.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/attributes/point_attribute.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/compression/attributes/attributes_decoder.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/compression/attributes/kd_tree_attributes_decoder.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/compression/attributes/sequential_attribute_decoder.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/compression/attributes/sequential_attribute_decoders_controller.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/compression/attributes/sequential_integer_attribute_decoder.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/compression/attributes/sequential_normal_attribute_decoder.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/compression/attributes/sequential_quantization_attribute_decoder.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/compression/bit_coders/adaptive_rans_bit_decoder.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/compression/bit_coders/direct_bit_decoder.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/compression/bit_coders/rans_bit_decoder.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/compression/bit_coders/symbol_bit_decoder.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/compression/decode.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/compression/draco_compression_options.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/compression/entropy/shannon_entropy.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/compression/entropy/symbol_decoding.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/compression/mesh/mesh_decoder.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/compression/mesh/mesh_edgebreaker_decoder.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/compression/mesh/mesh_edgebreaker_decoder_impl.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/compression/mesh/mesh_sequential_decoder.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/compression/point_cloud/algorithms/dynamic_integer_points_kd_tree_decoder.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/compression/point_cloud/algorithms/float_points_tree_decoder.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/compression/point_cloud/algorithms/integer_points_kd_tree_decoder.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/compression/point_cloud/point_cloud_decoder.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/compression/point_cloud/point_cloud_kd_tree_decoder.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/compression/point_cloud/point_cloud_sequential_decoder.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/core/bit_utils.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/core/bounding_box.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/core/cycle_timer.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/core/data_buffer.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/core/decoder_buffer.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/core/divide.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/core/draco_types.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/core/hash_utils.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/core/options.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/core/quantization_utils.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/core/status.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/mesh/corner_table.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/mesh/mesh.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/mesh/mesh_are_equivalent.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/mesh/mesh_attribute_corner_table.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/mesh/mesh_cleanup.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/mesh/mesh_features.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/mesh/mesh_misc_functions.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/mesh/mesh_splitter.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/mesh/mesh_stripifier.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/mesh/mesh_utils.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/mesh/triangle_soup_mesh_builder.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/metadata/geometry_metadata.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/metadata/metadata.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/metadata/metadata_decoder.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/metadata/property_attribute.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/metadata/property_table.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/metadata/structural_metadata.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/metadata/structural_metadata_schema.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/point_cloud/point_cloud.cc
    ${CMAKE_CURRENT_LIST_DIR}/draco/src/draco/point_cloud/point_cloud_builder.cc
)

set_target_properties(mbgl-vendor-draco PROPERTIES CXX_STANDARD 17 POSITION_INDEPENDENT_CODE ON)
target_compile_options(mbgl-vendor-draco PRIVATE -w)

target_include_directories(
    mbgl-vendor-draco SYSTEM
    PUBLIC ${CMAKE_CURRENT_LIST_DIR}/draco/src ${CMAKE_CURRENT_LIST_DIR}/draco-config
)

set_target_properties(
    mbgl-vendor-draco
    PROPERTIES
        INTERFACE_MAPLIBRE_NAME "Draco"
        INTERFACE_MAPLIBRE_URL "https://github.com/google/draco"
        INTERFACE_MAPLIBRE_AUTHOR "Google"
        INTERFACE_MAPLIBRE_LICENSE ${CMAKE_CURRENT_LIST_DIR}/draco/LICENSE
)
