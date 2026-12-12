#include "onnx.hxx"

#include <cstdint>
#include <fstream>
#include <string>
#include <string_view>

struct buffer_t
{
	std::vector< std::uint8_t > data;
};

static auto add_varint( buffer_t& out, std::uint64_t value ) -> void
{
	while ( value > 0x7f )
	{
		out.data.push_back( static_cast< std::uint8_t >( ( value & 0x7f ) | 0x80 ) );
		value >>= 7;
	}

	out.data.push_back( static_cast< std::uint8_t >( value ) );
}

static auto add_key( buffer_t& out, const int field, const int wire ) -> void
{
	add_varint( out, static_cast< std::uint64_t >( ( field << 3 ) | wire ) );
}

static auto add_int( buffer_t& out, const int field, const std::uint64_t value ) -> void
{
	add_key( out, field, 0 );
	add_varint( out, value );
}

static auto add_bytes( buffer_t& out, const int field, const void* bytes, const std::size_t size ) -> void
{
	add_key( out, field, 2 );
	add_varint( out, size );
	const auto* raw = static_cast< const std::uint8_t* >( bytes );
	out.data.insert( out.data.end( ), raw, raw + size );
}

static auto add_text( buffer_t& out, const int field, const std::string_view text ) -> void
{
	add_bytes( out, field, text.data( ), text.size( ) );
}

static auto add_message( buffer_t& out, const int field, const buffer_t& inner ) -> void
{
	add_bytes( out, field, inner.data.data( ), inner.data.size( ) );
}

static auto tensor_message( const std::string_view name, const std::vector< std::int64_t >& dims, const std::vector< float >& values ) -> buffer_t
{
	buffer_t message;

	for ( const std::int64_t dim : dims )
		add_int( message, 1, static_cast< std::uint64_t >( dim ) );

	add_int( message, 2, 1 );
	add_text( message, 8, name );
	add_bytes( message, 9, values.data( ), values.size( ) * sizeof( float ) );
	return message;
}

static auto shape_message( const std::vector< std::int64_t >& dims, const int symbolic ) -> buffer_t
{
	buffer_t shape;

	for ( int index = 0; index < static_cast< int >( dims.size( ) ); ++index )
	{
		buffer_t dim;

		if ( index == symbolic )
			add_text( dim, 2, "batch" );
		else
			add_int( dim, 1, static_cast< std::uint64_t >( dims[ static_cast< std::size_t >( index ) ] ) );

		add_message( shape, 1, dim );
	}

	return shape;
}

static auto value_message( const std::string_view name, const std::vector< std::int64_t >& dims, const int symbolic ) -> buffer_t
{
	buffer_t tensor;
	add_int( tensor, 1, 1 );
	add_message( tensor, 2, shape_message( dims, symbolic ) );

	buffer_t type;
	add_message( type, 1, tensor );

	buffer_t value;
	add_text( value, 1, name );
	add_message( value, 2, type );
	return value;
}

static auto ints_attribute( const std::string_view name, const std::vector< std::int64_t >& values ) -> buffer_t
{
	buffer_t attribute;
	add_text( attribute, 1, name );
	add_int( attribute, 20, 7 );

	for ( const std::int64_t value : values )
		add_int( attribute, 8, static_cast< std::uint64_t >( value ) );

	return attribute;
}

static auto int_attribute( const std::string_view name, const std::int64_t value ) -> buffer_t
{
	buffer_t attribute;
	add_text( attribute, 1, name );
	add_int( attribute, 20, 2 );
	add_int( attribute, 3, static_cast< std::uint64_t >( value ) );
	return attribute;
}

static auto node_message( const std::string_view op, const std::vector< std::string_view >& inputs, const std::string_view output, const std::vector< buffer_t >& attributes ) -> buffer_t
{
	buffer_t node;

	for ( const std::string_view input : inputs )
		add_text( node, 1, input );

	add_text( node, 2, output );
	add_text( node, 4, op );

	for ( const buffer_t& attribute : attributes )
		add_message( node, 5, attribute );

	return node;
}

auto train::write_onnx( const std::filesystem::path& path, const weights_t& weights ) -> bool
{
	buffer_t graph;
	add_message( graph, 1, node_message( "Conv", { "squares", "conv1_w", "conv1_b" }, "conv1", { ints_attribute( "kernel_shape", { 3, 3 } ), ints_attribute( "pads", { 1, 1, 1, 1 } ), ints_attribute( "strides", { 1, 1 } ) } ) );
	add_message( graph, 1, node_message( "Relu", { "conv1" }, "relu1", { } ) );
	add_message( graph, 1, node_message( "MaxPool", { "relu1" }, "pool1", { ints_attribute( "kernel_shape", { 2, 2 } ), ints_attribute( "strides", { 2, 2 } ) } ) );
	add_message( graph, 1, node_message( "Conv", { "pool1", "conv2_w", "conv2_b" }, "conv2", { ints_attribute( "kernel_shape", { 3, 3 } ), ints_attribute( "pads", { 1, 1, 1, 1 } ), ints_attribute( "strides", { 1, 1 } ) } ) );
	add_message( graph, 1, node_message( "Relu", { "conv2" }, "relu2", { } ) );
	add_message( graph, 1, node_message( "MaxPool", { "relu2" }, "pool2", { ints_attribute( "kernel_shape", { 2, 2 } ), ints_attribute( "strides", { 2, 2 } ) } ) );
	add_message( graph, 1, node_message( "Conv", { "pool2", "conv3_w", "conv3_b" }, "conv3", { ints_attribute( "kernel_shape", { 3, 3 } ), ints_attribute( "pads", { 1, 1, 1, 1 } ), ints_attribute( "strides", { 1, 1 } ) } ) );
	add_message( graph, 1, node_message( "Relu", { "conv3" }, "relu3", { } ) );
	add_message( graph, 1, node_message( "MaxPool", { "relu3" }, "pool3", { ints_attribute( "kernel_shape", { 2, 2 } ), ints_attribute( "strides", { 2, 2 } ) } ) );
	add_message( graph, 1, node_message( "GlobalAveragePool", { "pool3" }, "gap", { } ) );
	add_message( graph, 1, node_message( "Flatten", { "gap" }, "flat", { int_attribute( "axis", 1 ) } ) );
	add_message( graph, 1, node_message( "Gemm", { "flat", "linear_w", "linear_b" }, "logits", { int_attribute( "transB", 1 ) } ) );
	add_text( graph, 2, "piece_net" );
	add_message( graph, 5, tensor_message( "conv1_w", { 32, 3, 3, 3 }, weights.conv_w[ 0 ] ) );
	add_message( graph, 5, tensor_message( "conv1_b", { 32 }, weights.conv_b[ 0 ] ) );
	add_message( graph, 5, tensor_message( "conv2_w", { 64, 32, 3, 3 }, weights.conv_w[ 1 ] ) );
	add_message( graph, 5, tensor_message( "conv2_b", { 64 }, weights.conv_b[ 1 ] ) );
	add_message( graph, 5, tensor_message( "conv3_w", { 128, 64, 3, 3 }, weights.conv_w[ 2 ] ) );
	add_message( graph, 5, tensor_message( "conv3_b", { 128 }, weights.conv_b[ 2 ] ) );
	add_message( graph, 5, tensor_message( "linear_w", { 13, 128 }, weights.linear_w ) );
	add_message( graph, 5, tensor_message( "linear_b", { 13 }, weights.linear_b ) );
	add_message( graph, 11, value_message( "squares", { 0, 3, 48, 48 }, 0 ) );
	add_message( graph, 12, value_message( "logits", { 0, 13 }, 0 ) );

	buffer_t opset;
	add_text( opset, 1, "" );
	add_int( opset, 2, 12 );

	buffer_t model;
	add_int( model, 1, 7 );
	add_text( model, 2, "lucky-train" );
	add_message( model, 7, graph );
	add_message( model, 8, opset );

	std::ofstream file( path, std::ios::binary );

	if ( !file )
		return false;

	file.write( reinterpret_cast< const char* >( model.data.data( ) ), static_cast< std::streamsize >( model.data.size( ) ) );
	return static_cast< bool >( file );
}
