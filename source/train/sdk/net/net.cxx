#include "net.hxx"

#include <sdk/onnx/onnx.hxx>

#include <algorithm>
#include <cmath>
#include <iostream>
#include <random>
#include <thread>

static constexpr int image_side	 = 48;
static constexpr int class_count = 13;
static constexpr float batch_eps = 1.0e-5f;

struct param_t
{
	std::vector< float > value;
	std::vector< float > grad;
	std::vector< float > moment;
	std::vector< float > velocity;
};

struct conv_t
{
	int in	= 0;
	int out = 0;
	param_t weight;
	param_t bias;
	param_t gamma;
	param_t beta;
	std::vector< float > running_mean;
	std::vector< float > running_var;
};

static auto resize_param( param_t& param, const int count ) -> void
{
	param.value.assign( static_cast< std::size_t >( count ), 0.f );
	param.grad.assign( static_cast< std::size_t >( count ), 0.f );
	param.moment.assign( static_cast< std::size_t >( count ), 0.f );
	param.velocity.assign( static_cast< std::size_t >( count ), 0.f );
}

static auto kaiming( std::vector< float >& value, const int fan, std::mt19937& rng ) -> void
{
	const float bound = std::sqrt( 6.f / static_cast< float >( std::max( fan, 1 ) ) );
	std::uniform_real_distribution< float > roll( -bound, bound );

	for ( float& item : value )
		item = roll( rng );
}

static auto zero_grad( param_t& param ) -> void
{
	std::fill( param.grad.begin( ), param.grad.end( ), 0.f );
}

static auto adam( param_t& param, const int step, const float lr ) -> void
{
	const float beta1 = 0.9f;
	const float beta2 = 0.999f;
	const float fix1  = 1.f - std::pow( beta1, static_cast< float >( step ) );
	const float fix2  = 1.f - std::pow( beta2, static_cast< float >( step ) );

	for ( std::size_t index = 0; index < param.value.size( ); ++index )
	{
		const float grad		= param.grad[ index ];
		param.moment[ index ]	= beta1 * param.moment[ index ] + ( 1.f - beta1 ) * grad;
		param.velocity[ index ] = beta2 * param.velocity[ index ] + ( 1.f - beta2 ) * grad * grad;
		const float moment		= param.moment[ index ] / fix1;
		const float velocity	= param.velocity[ index ] / fix2;
		param.value[ index ] -= lr * moment / ( std::sqrt( velocity ) + 1.0e-8f );
	}
}

static auto conv_forward( const float* input, const int count, const int channels, const int side, const conv_t& layer, float* output ) -> void
{
	const int workers = std::max( 1, std::min( count, static_cast< int >( std::thread::hardware_concurrency( ) ) ) );
	std::vector< std::thread > pool;
	pool.reserve( static_cast< std::size_t >( workers ) );

	for ( int worker = 0; worker < workers; ++worker )
	{
		const int begin = count * worker / workers;
		const int end	= count * ( worker + 1 ) / workers;
		pool.emplace_back( [ &, begin, end ]( ) {
			for ( int sample = begin; sample < end; ++sample )
			{
				for ( int out = 0; out < layer.out; ++out )
				{
					for ( int y = 0; y < side; ++y )
					{
						for ( int x = 0; x < side; ++x )
						{
							float sum = layer.bias.value[ static_cast< std::size_t >( out ) ];

							for ( int in = 0; in < layer.in; ++in )
							{
								for ( int ky = 0; ky < 3; ++ky )
								{
									const int iy = y + ky - 1;

									if ( iy < 0 || iy >= side )
										continue;

									for ( int kx = 0; kx < 3; ++kx )
									{
										const int ix = x + kx - 1;

										if ( ix < 0 || ix >= side )
											continue;

										const std::size_t input_index  = ( ( static_cast< std::size_t >( sample ) * static_cast< std::size_t >( channels ) + static_cast< std::size_t >( in ) ) * static_cast< std::size_t >( side ) + static_cast< std::size_t >( iy ) ) * static_cast< std::size_t >( side ) + static_cast< std::size_t >( ix );
										const std::size_t weight_index = ( ( static_cast< std::size_t >( out ) * static_cast< std::size_t >( layer.in ) + static_cast< std::size_t >( in ) ) * 3 + static_cast< std::size_t >( ky ) ) * 3 + static_cast< std::size_t >( kx );
										sum += input[ input_index ] * layer.weight.value[ weight_index ];
									}
								}
							}

							const std::size_t output_index = ( ( static_cast< std::size_t >( sample ) * static_cast< std::size_t >( layer.out ) + static_cast< std::size_t >( out ) ) * static_cast< std::size_t >( side ) + static_cast< std::size_t >( y ) ) * static_cast< std::size_t >( side ) + static_cast< std::size_t >( x );
							output[ output_index ]		   = sum;
						}
					}
				}
			}
		} );
	}

	for ( std::thread& thread : pool )
		thread.join( );
}

static auto conv_backward( const float* input, const float* incoming, const int count, const int channels, const int side, conv_t& layer, float* input_grad ) -> void
{
	std::fill( layer.weight.grad.begin( ), layer.weight.grad.end( ), 0.f );
	std::fill( layer.bias.grad.begin( ), layer.bias.grad.end( ), 0.f );

	if ( input_grad != nullptr )
		std::fill( input_grad, input_grad + static_cast< std::size_t >( count ) * static_cast< std::size_t >( channels ) * static_cast< std::size_t >( side ) * static_cast< std::size_t >( side ), 0.f );

	for ( int sample = 0; sample < count; ++sample )
	{
		for ( int out = 0; out < layer.out; ++out )
		{
			for ( int y = 0; y < side; ++y )
			{
				for ( int x = 0; x < side; ++x )
				{
					const std::size_t output_index = ( ( static_cast< std::size_t >( sample ) * static_cast< std::size_t >( layer.out ) + static_cast< std::size_t >( out ) ) * static_cast< std::size_t >( side ) + static_cast< std::size_t >( y ) ) * static_cast< std::size_t >( side ) + static_cast< std::size_t >( x );
					const float grad			   = incoming[ output_index ];
					layer.bias.grad[ static_cast< std::size_t >( out ) ] += grad;

					for ( int in = 0; in < layer.in; ++in )
					{
						for ( int ky = 0; ky < 3; ++ky )
						{
							const int iy = y + ky - 1;

							if ( iy < 0 || iy >= side )
								continue;

							for ( int kx = 0; kx < 3; ++kx )
							{
								const int ix = x + kx - 1;

								if ( ix < 0 || ix >= side )
									continue;

								const std::size_t input_index  = ( ( static_cast< std::size_t >( sample ) * static_cast< std::size_t >( channels ) + static_cast< std::size_t >( in ) ) * static_cast< std::size_t >( side ) + static_cast< std::size_t >( iy ) ) * static_cast< std::size_t >( side ) + static_cast< std::size_t >( ix );
								const std::size_t weight_index = ( ( static_cast< std::size_t >( out ) * static_cast< std::size_t >( layer.in ) + static_cast< std::size_t >( in ) ) * 3 + static_cast< std::size_t >( ky ) ) * 3 + static_cast< std::size_t >( kx );
								layer.weight.grad[ weight_index ] += input[ input_index ] * grad;

								if ( input_grad != nullptr )
									input_grad[ input_index ] += layer.weight.value[ weight_index ] * grad;
							}
						}
					}
				}
			}
		}
	}
}

static auto batch_norm( const float* input, float* output, const int count, const int channels, const int side, conv_t& layer, float* saved_mean, float* saved_inv, const bool train ) -> void
{
	const int spatial = side * side;
	const int total	  = count * spatial;

	for ( int channel = 0; channel < channels; ++channel )
	{
		float mean = layer.running_mean[ static_cast< std::size_t >( channel ) ];
		float inv  = 1.f / std::sqrt( layer.running_var[ static_cast< std::size_t >( channel ) ] + batch_eps );

		if ( train )
		{
			double sum = 0.0;

			for ( int sample = 0; sample < count; ++sample )
			{
				for ( int offset = 0; offset < spatial; ++offset )
				{
					const std::size_t index = ( static_cast< std::size_t >( sample ) * static_cast< std::size_t >( channels ) + static_cast< std::size_t >( channel ) ) * static_cast< std::size_t >( spatial ) + static_cast< std::size_t >( offset );
					sum += input[ index ];
				}
			}

			mean			= static_cast< float >( sum / static_cast< double >( total ) );
			double variance = 0.0;

			for ( int sample = 0; sample < count; ++sample )
			{
				for ( int offset = 0; offset < spatial; ++offset )
				{
					const std::size_t index = ( static_cast< std::size_t >( sample ) * static_cast< std::size_t >( channels ) + static_cast< std::size_t >( channel ) ) * static_cast< std::size_t >( spatial ) + static_cast< std::size_t >( offset );
					const double delta		= static_cast< double >( input[ index ] ) - mean;
					variance += delta * delta;
				}
			}

			const float biased											= static_cast< float >( variance / static_cast< double >( total ) );
			inv															= 1.f / std::sqrt( biased + batch_eps );
			saved_mean[ channel ]										= mean;
			saved_inv[ channel ]										= inv;
			const float unbiased										= total > 1 ? biased * static_cast< float >( total ) / static_cast< float >( total - 1 ) : biased;
			layer.running_mean[ static_cast< std::size_t >( channel ) ] = 0.9f * layer.running_mean[ static_cast< std::size_t >( channel ) ] + 0.1f * mean;
			layer.running_var[ static_cast< std::size_t >( channel ) ]	= 0.9f * layer.running_var[ static_cast< std::size_t >( channel ) ] + 0.1f * unbiased;
		}

		const float gamma = layer.gamma.value[ static_cast< std::size_t >( channel ) ];
		const float beta  = layer.beta.value[ static_cast< std::size_t >( channel ) ];

		for ( int sample = 0; sample < count; ++sample )
		{
			for ( int offset = 0; offset < spatial; ++offset )
			{
				const std::size_t index = ( static_cast< std::size_t >( sample ) * static_cast< std::size_t >( channels ) + static_cast< std::size_t >( channel ) ) * static_cast< std::size_t >( spatial ) + static_cast< std::size_t >( offset );
				output[ index ]			= gamma * ( input[ index ] - mean ) * inv + beta;
			}
		}
	}
}

static auto batch_norm_backward( const float* input, const float* incoming, const int count, const int channels, const int side, conv_t& layer, const float* saved_mean, const float* saved_inv, float* input_grad ) -> void
{
	const int spatial = side * side;
	const int total	  = count * spatial;
	std::fill( layer.gamma.grad.begin( ), layer.gamma.grad.end( ), 0.f );
	std::fill( layer.beta.grad.begin( ), layer.beta.grad.end( ), 0.f );

	for ( int channel = 0; channel < channels; ++channel )
	{
		const float mean  = saved_mean[ channel ];
		const float inv	  = saved_inv[ channel ];
		const float gamma = layer.gamma.value[ static_cast< std::size_t >( channel ) ];
		double dgamma	  = 0.0;
		double dbeta	  = 0.0;
		double sum_dx	  = 0.0;
		double sum_dx_hat = 0.0;

		for ( int sample = 0; sample < count; ++sample )
		{
			for ( int offset = 0; offset < spatial; ++offset )
			{
				const std::size_t index = ( static_cast< std::size_t >( sample ) * static_cast< std::size_t >( channels ) + static_cast< std::size_t >( channel ) ) * static_cast< std::size_t >( spatial ) + static_cast< std::size_t >( offset );
				const float hat			= ( input[ index ] - mean ) * inv;
				const float upstream	= incoming[ index ];
				dgamma += static_cast< double >( upstream ) * hat;
				dbeta += upstream;
				const float dxhat = upstream * gamma;
				sum_dx += dxhat;
				sum_dx_hat += static_cast< double >( dxhat ) * hat;
			}
		}

		layer.gamma.grad[ static_cast< std::size_t >( channel ) ] = static_cast< float >( dgamma );
		layer.beta.grad[ static_cast< std::size_t >( channel ) ]  = static_cast< float >( dbeta );

		for ( int sample = 0; sample < count; ++sample )
		{
			for ( int offset = 0; offset < spatial; ++offset )
			{
				const std::size_t index = ( static_cast< std::size_t >( sample ) * static_cast< std::size_t >( channels ) + static_cast< std::size_t >( channel ) ) * static_cast< std::size_t >( spatial ) + static_cast< std::size_t >( offset );
				const float hat			= ( input[ index ] - mean ) * inv;
				const float dxhat		= incoming[ index ] * gamma;
				input_grad[ index ]		= inv * ( dxhat - static_cast< float >( sum_dx / total ) - hat * static_cast< float >( sum_dx_hat / total ) );
			}
		}
	}
}

static auto relu_mask( float* grad, const float* pre, const int size ) -> void
{
	for ( int index = 0; index < size; ++index )
	{
		if ( pre[ index ] <= 0.f )
			grad[ index ] = 0.f;
	}
}

static auto pool_forward( const float* input, const int count, const int channels, const int side, float* output, int* index_out ) -> void
{
	const int pooled = side / 2;

	for ( int sample = 0; sample < count; ++sample )
	{
		for ( int channel = 0; channel < channels; ++channel )
		{
			for ( int y = 0; y < pooled; ++y )
			{
				for ( int x = 0; x < pooled; ++x )
				{
					float best			   = -1.0e30f;
					int chosen			   = 0;
					const std::size_t base = ( static_cast< std::size_t >( sample ) * static_cast< std::size_t >( channels ) + static_cast< std::size_t >( channel ) ) * static_cast< std::size_t >( side ) * static_cast< std::size_t >( side );

					for ( int ky = 0; ky < 2; ++ky )
					{
						for ( int kx = 0; kx < 2; ++kx )
						{
							const int iy	  = y * 2 + ky;
							const int ix	  = x * 2 + kx;
							const float value = input[ base + static_cast< std::size_t >( iy ) * static_cast< std::size_t >( side ) + static_cast< std::size_t >( ix ) ];

							if ( value > best )
							{
								best   = value;
								chosen = ky * 2 + kx;
							}
						}
					}

					const std::size_t at = ( ( static_cast< std::size_t >( sample ) * static_cast< std::size_t >( channels ) + static_cast< std::size_t >( channel ) ) * static_cast< std::size_t >( pooled ) + static_cast< std::size_t >( y ) ) * static_cast< std::size_t >( pooled ) + static_cast< std::size_t >( x );
					output[ at ]		 = best;
					index_out[ at ]		 = chosen;
				}
			}
		}
	}
}

static auto pool_backward( const float* incoming, const int* chosen, const int count, const int channels, const int side, float* input_grad ) -> void
{
	const int pooled = side / 2;
	std::fill( input_grad, input_grad + static_cast< std::size_t >( count ) * static_cast< std::size_t >( channels ) * static_cast< std::size_t >( side ) * static_cast< std::size_t >( side ), 0.f );

	for ( int sample = 0; sample < count; ++sample )
	{
		for ( int channel = 0; channel < channels; ++channel )
		{
			for ( int y = 0; y < pooled; ++y )
			{
				for ( int x = 0; x < pooled; ++x )
				{
					const std::size_t at = ( ( static_cast< std::size_t >( sample ) * static_cast< std::size_t >( channels ) + static_cast< std::size_t >( channel ) ) * static_cast< std::size_t >( pooled ) + static_cast< std::size_t >( y ) ) * static_cast< std::size_t >( pooled ) + static_cast< std::size_t >( x );
					const int pick		 = chosen[ at ];
					const int iy		 = y * 2 + pick / 2;
					const int ix		 = x * 2 + pick % 2;
					const std::size_t to = ( ( static_cast< std::size_t >( sample ) * static_cast< std::size_t >( channels ) + static_cast< std::size_t >( channel ) ) * static_cast< std::size_t >( side ) + static_cast< std::size_t >( iy ) ) * static_cast< std::size_t >( side ) + static_cast< std::size_t >( ix );
					input_grad[ to ] += incoming[ at ];
				}
			}
		}
	}
}

static auto gap_forward( const float* input, const int count, const int channels, const int side, float* output ) -> void
{
	const int spatial = side * side;

	for ( int sample = 0; sample < count; ++sample )
	{
		for ( int channel = 0; channel < channels; ++channel )
		{
			double sum			   = 0.0;
			const std::size_t base = ( static_cast< std::size_t >( sample ) * static_cast< std::size_t >( channels ) + static_cast< std::size_t >( channel ) ) * static_cast< std::size_t >( spatial );

			for ( int offset = 0; offset < spatial; ++offset )
				sum += input[ base + static_cast< std::size_t >( offset ) ];

			output[ static_cast< std::size_t >( sample ) * static_cast< std::size_t >( channels ) + static_cast< std::size_t >( channel ) ] = static_cast< float >( sum / static_cast< double >( spatial ) );
		}
	}
}

static auto activate( float* data, const float* source, const int size ) -> void
{
	for ( int index = 0; index < size; ++index )
		data[ index ] = source[ index ] > 0.f ? source[ index ] : 0.f;
}

struct model_t
{
	conv_t blocks[ 3 ];
	param_t linear_w;
	param_t linear_b;
};

static auto make_model( std::mt19937& rng ) -> model_t
{
	model_t model;
	const int ins[ 3 ]	= { 3, 32, 64 };
	const int outs[ 3 ] = { 32, 64, 128 };

	for ( int block = 0; block < 3; ++block )
	{
		conv_t& layer = model.blocks[ block ];
		layer.in	  = ins[ block ];
		layer.out	  = outs[ block ];
		resize_param( layer.weight, layer.out * layer.in * 9 );
		resize_param( layer.bias, layer.out );
		resize_param( layer.gamma, layer.out );
		resize_param( layer.beta, layer.out );
		kaiming( layer.weight.value, layer.in * 9, rng );
		std::fill( layer.gamma.value.begin( ), layer.gamma.value.end( ), 1.f );
		layer.running_mean.assign( static_cast< std::size_t >( layer.out ), 0.f );
		layer.running_var.assign( static_cast< std::size_t >( layer.out ), 1.f );
	}

	resize_param( model.linear_w, class_count * 128 );
	resize_param( model.linear_b, class_count );
	kaiming( model.linear_w.value, 128, rng );
	return model;
}

static auto fold_conv( const conv_t& layer, std::vector< float >& weight, std::vector< float >& bias ) -> void
{
	weight.resize( layer.weight.value.size( ) );
	bias.resize( static_cast< std::size_t >( layer.out ) );

	for ( int out = 0; out < layer.out; ++out )
	{
		const float scale = layer.gamma.value[ static_cast< std::size_t >( out ) ] / std::sqrt( layer.running_var[ static_cast< std::size_t >( out ) ] + batch_eps );

		for ( int in = 0; in < layer.in * 9; ++in )
			weight[ static_cast< std::size_t >( out * layer.in * 9 + in ) ] = layer.weight.value[ static_cast< std::size_t >( out * layer.in * 9 + in ) ] * scale;

		bias[ static_cast< std::size_t >( out ) ] = scale * ( layer.bias.value[ static_cast< std::size_t >( out ) ] - layer.running_mean[ static_cast< std::size_t >( out ) ] ) + layer.beta.value[ static_cast< std::size_t >( out ) ];
	}
}

auto train::fit( const std::vector< sample_t >& data, const int epochs, const int batch, const float lr, const std::filesystem::path& out ) -> float
{
	std::mt19937 rng( 1 );
	model_t model		  = make_model( rng );
	const int split		  = std::max( 1, static_cast< int >( data.size( ) ) * 9 / 10 );
	const int train_count = std::min( split, static_cast< int >( data.size( ) ) );
	std::vector< int > order( static_cast< std::size_t >( train_count ) );

	for ( int index = 0; index < train_count; ++index )
		order[ static_cast< std::size_t >( index ) ] = index;

	const int capacity = std::max( batch, 1 );
	std::vector< float > input( static_cast< std::size_t >( capacity ) * 3 * image_side * image_side );
	std::vector< float > conv_a( static_cast< std::size_t >( capacity ) * 32 * 48 * 48 );
	std::vector< float > norm_a( conv_a.size( ) );
	std::vector< float > relu_a( conv_a.size( ) );
	std::vector< float > pool_a( static_cast< std::size_t >( capacity ) * 32 * 24 * 24 );
	std::vector< int > pick_a( pool_a.size( ) );
	std::vector< float > conv_b( static_cast< std::size_t >( capacity ) * 64 * 24 * 24 );
	std::vector< float > norm_b( conv_b.size( ) );
	std::vector< float > relu_b( conv_b.size( ) );
	std::vector< float > pool_b( static_cast< std::size_t >( capacity ) * 64 * 12 * 12 );
	std::vector< int > pick_b( pool_b.size( ) );
	std::vector< float > conv_c( static_cast< std::size_t >( capacity ) * 128 * 12 * 12 );
	std::vector< float > norm_c( conv_c.size( ) );
	std::vector< float > relu_c( conv_c.size( ) );
	std::vector< float > pool_c( static_cast< std::size_t >( capacity ) * 128 * 6 * 6 );
	std::vector< int > pick_c( pool_c.size( ) );
	std::vector< float > pooled( static_cast< std::size_t >( capacity ) * 128 );
	std::vector< float > logits( static_cast< std::size_t >( capacity ) * class_count );
	std::vector< float > dlogits( logits.size( ) );
	std::vector< float > dpool( pooled.size( ) );
	std::vector< float > grad_pool_c( pool_c.size( ) );
	std::vector< float > grad_c( conv_c.size( ) );
	std::vector< float > grad_pool_b( pool_b.size( ) );
	std::vector< float > grad_b( conv_b.size( ) );
	std::vector< float > grad_pool_a( pool_a.size( ) );
	std::vector< float > grad_a( conv_a.size( ) );
	std::vector< float > mean_a( 32 ), inv_a( 32 ), mean_b( 64 ), inv_b( 64 ), mean_c( 128 ), inv_c( 128 );
	float best = 0.f;

	auto forward = [ & ]( const int count, const bool train ) {
		conv_forward( input.data( ), count, 3, 48, model.blocks[ 0 ], conv_a.data( ) );
		batch_norm( conv_a.data( ), norm_a.data( ), count, 32, 48, model.blocks[ 0 ], mean_a.data( ), inv_a.data( ), train );
		activate( relu_a.data( ), norm_a.data( ), count * 32 * 48 * 48 );
		pool_forward( relu_a.data( ), count, 32, 48, pool_a.data( ), pick_a.data( ) );
		conv_forward( pool_a.data( ), count, 32, 24, model.blocks[ 1 ], conv_b.data( ) );
		batch_norm( conv_b.data( ), norm_b.data( ), count, 64, 24, model.blocks[ 1 ], mean_b.data( ), inv_b.data( ), train );
		activate( relu_b.data( ), norm_b.data( ), count * 64 * 24 * 24 );
		pool_forward( relu_b.data( ), count, 64, 24, pool_b.data( ), pick_b.data( ) );
		conv_forward( pool_b.data( ), count, 64, 12, model.blocks[ 2 ], conv_c.data( ) );
		batch_norm( conv_c.data( ), norm_c.data( ), count, 128, 12, model.blocks[ 2 ], mean_c.data( ), inv_c.data( ), train );
		activate( relu_c.data( ), norm_c.data( ), count * 128 * 12 * 12 );
		pool_forward( relu_c.data( ), count, 128, 12, pool_c.data( ), pick_c.data( ) );
		gap_forward( pool_c.data( ), count, 128, 6, pooled.data( ) );

		for ( int sample = 0; sample < count; ++sample )
		{
			for ( int klass = 0; klass < class_count; ++klass )
			{
				float sum = model.linear_b.value[ static_cast< std::size_t >( klass ) ];

				for ( int feature = 0; feature < 128; ++feature )
					sum += pooled[ static_cast< std::size_t >( sample ) * 128 + static_cast< std::size_t >( feature ) ] * model.linear_w.value[ static_cast< std::size_t >( klass ) * 128 + static_cast< std::size_t >( feature ) ];

				logits[ static_cast< std::size_t >( sample ) * class_count + static_cast< std::size_t >( klass ) ] = sum;
			}
		}
	};

	int step = 0;

	for ( int epoch = 0; epoch < epochs; ++epoch )
	{
		std::shuffle( order.begin( ), order.end( ), rng );
		double loss_sum = 0.0;
		int seen		= 0;

		for ( int start = 0; start < train_count; start += capacity )
		{
			const int count = std::min( capacity, train_count - start );

			for ( int sample = 0; sample < count; ++sample )
			{
				const sample_t& item = data[ static_cast< std::size_t >( order[ static_cast< std::size_t >( start + sample ) ] ) ];
				std::copy( item.image.begin( ), item.image.end( ), input.begin( ) + static_cast< std::size_t >( sample ) * item.image.size( ) );
			}

			forward( count, true );
			std::fill( dlogits.begin( ), dlogits.end( ), 0.f );
			std::fill( dpool.begin( ), dpool.end( ), 0.f );
			zero_grad( model.linear_w );
			zero_grad( model.linear_b );

			for ( int block = 0; block < 3; ++block )
			{
				zero_grad( model.blocks[ block ].weight );
				zero_grad( model.blocks[ block ].bias );
				zero_grad( model.blocks[ block ].gamma );
				zero_grad( model.blocks[ block ].beta );
			}

			for ( int sample = 0; sample < count; ++sample )
			{
				const int label = data[ static_cast< std::size_t >( order[ static_cast< std::size_t >( start + sample ) ] ) ].label;
				float peak		= logits[ static_cast< std::size_t >( sample ) * class_count ];

				for ( int klass = 1; klass < class_count; ++klass )
					peak = std::max( peak, logits[ static_cast< std::size_t >( sample ) * class_count + static_cast< std::size_t >( klass ) ] );

				float denom = 0.f;

				for ( int klass = 0; klass < class_count; ++klass )
				{
					const float prob																					= std::exp( logits[ static_cast< std::size_t >( sample ) * class_count + static_cast< std::size_t >( klass ) ] - peak );
					dlogits[ static_cast< std::size_t >( sample ) * class_count + static_cast< std::size_t >( klass ) ] = prob;
					denom += prob;
				}

				for ( int klass = 0; klass < class_count; ++klass )
					dlogits[ static_cast< std::size_t >( sample ) * class_count + static_cast< std::size_t >( klass ) ] /= denom;

				const float probability = dlogits[ static_cast< std::size_t >( sample ) * class_count + static_cast< std::size_t >( label ) ];
				dlogits[ static_cast< std::size_t >( sample ) * class_count + static_cast< std::size_t >( label ) ] -= 1.f;
				loss_sum += -std::log( std::max( probability, 1.0e-8f ) );
			}

			const float scale = 1.f / static_cast< float >( count );

			for ( float& grad : dlogits )
				grad *= scale;

			seen += count;

			for ( int sample = 0; sample < count; ++sample )
			{
				for ( int klass = 0; klass < class_count; ++klass )
				{
					const float grad = dlogits[ static_cast< std::size_t >( sample ) * class_count + static_cast< std::size_t >( klass ) ];
					model.linear_b.grad[ static_cast< std::size_t >( klass ) ] += grad;

					for ( int feature = 0; feature < 128; ++feature )
					{
						model.linear_w.grad[ static_cast< std::size_t >( klass ) * 128 + static_cast< std::size_t >( feature ) ] += grad * pooled[ static_cast< std::size_t >( sample ) * 128 + static_cast< std::size_t >( feature ) ];
						dpool[ static_cast< std::size_t >( sample ) * 128 + static_cast< std::size_t >( feature ) ] += grad * model.linear_w.value[ static_cast< std::size_t >( klass ) * 128 + static_cast< std::size_t >( feature ) ];
					}
				}
			}

			for ( int sample = 0; sample < count; ++sample )
			{
				for ( int channel = 0; channel < 128; ++channel )
				{
					const float spread = dpool[ static_cast< std::size_t >( sample ) * 128 + static_cast< std::size_t >( channel ) ] / 36.f;

					for ( int offset = 0; offset < 36; ++offset )
						grad_pool_c[ ( static_cast< std::size_t >( sample ) * 128 + static_cast< std::size_t >( channel ) ) * 36 + static_cast< std::size_t >( offset ) ] = spread;
				}
			}

			pool_backward( grad_pool_c.data( ), pick_c.data( ), count, 128, 12, grad_c.data( ) );
			relu_mask( grad_c.data( ), norm_c.data( ), count * 128 * 12 * 12 );
			batch_norm_backward( conv_c.data( ), grad_c.data( ), count, 128, 12, model.blocks[ 2 ], mean_c.data( ), inv_c.data( ), grad_c.data( ) );
			conv_backward( pool_b.data( ), grad_c.data( ), count, 64, 12, model.blocks[ 2 ], grad_pool_b.data( ) );
			pool_backward( grad_pool_b.data( ), pick_b.data( ), count, 64, 24, grad_b.data( ) );
			relu_mask( grad_b.data( ), norm_b.data( ), count * 64 * 24 * 24 );
			batch_norm_backward( conv_b.data( ), grad_b.data( ), count, 64, 24, model.blocks[ 1 ], mean_b.data( ), inv_b.data( ), grad_b.data( ) );
			conv_backward( pool_a.data( ), grad_b.data( ), count, 32, 24, model.blocks[ 1 ], grad_pool_a.data( ) );
			pool_backward( grad_pool_a.data( ), pick_a.data( ), count, 32, 48, grad_a.data( ) );
			relu_mask( grad_a.data( ), norm_a.data( ), count * 32 * 48 * 48 );
			batch_norm_backward( conv_a.data( ), grad_a.data( ), count, 32, 48, model.blocks[ 0 ], mean_a.data( ), inv_a.data( ), grad_a.data( ) );
			conv_backward( input.data( ), grad_a.data( ), count, 3, 48, model.blocks[ 0 ], nullptr );
			++step;
			adam( model.linear_w, step, lr );
			adam( model.linear_b, step, lr );

			for ( int block = 0; block < 3; ++block )
			{
				adam( model.blocks[ block ].weight, step, lr );
				adam( model.blocks[ block ].bias, step, lr );
				adam( model.blocks[ block ].gamma, step, lr );
				adam( model.blocks[ block ].beta, step, lr );
			}

			std::fill( dpool.begin( ), dpool.end( ), 0.f );
		}

		int correct = 0;
		int total	= 0;

		for ( int start = train_count; start < static_cast< int >( data.size( ) ); start += capacity )
		{
			const int count = std::min( capacity, static_cast< int >( data.size( ) ) - start );

			for ( int sample = 0; sample < count; ++sample )
			{
				const sample_t& item = data[ static_cast< std::size_t >( start + sample ) ];
				std::copy( item.image.begin( ), item.image.end( ), input.begin( ) + static_cast< std::size_t >( sample ) * item.image.size( ) );
			}

			forward( count, false );

			for ( int sample = 0; sample < count; ++sample )
			{
				int arg			 = 0;
				float best_logit = logits[ static_cast< std::size_t >( sample ) * class_count ];

				for ( int klass = 1; klass < class_count; ++klass )
				{
					const float value = logits[ static_cast< std::size_t >( sample ) * class_count + static_cast< std::size_t >( klass ) ];

					if ( value > best_logit )
					{
						best_logit = value;
						arg		   = klass;
					}
				}

				if ( arg == data[ static_cast< std::size_t >( start + sample ) ].label )
					++correct;

				++total;
			}
		}

		const float accuracy = total > 0 ? static_cast< float >( correct ) / static_cast< float >( total ) : 0.f;
		best				 = std::max( best, accuracy );
		std::cout << "epoch " << epoch + 1 << "/" << epochs << " loss " << ( seen > 0 ? loss_sum / static_cast< double >( seen ) : loss_sum ) << " acc " << accuracy << '\n';
	}

	weights_t packed;
	fold_conv( model.blocks[ 0 ], packed.conv_w[ 0 ], packed.conv_b[ 0 ] );
	fold_conv( model.blocks[ 1 ], packed.conv_w[ 1 ], packed.conv_b[ 1 ] );
	fold_conv( model.blocks[ 2 ], packed.conv_w[ 2 ], packed.conv_b[ 2 ] );
	packed.linear_w = model.linear_w.value;
	packed.linear_b = model.linear_b.value;

	if ( !write_onnx( out, packed ) )
		return best;

	std::cout << "exported " << out.string( ) << '\n';
	return best;
}
