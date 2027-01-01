//=========================================================================
//
//  Texture.cpp
//
//=========================================================================

//=========================================================================
//  INCLUDES
//=========================================================================

#include "Texture.hpp"
#include "TextureFile.hpp"
#include "e_Engine.hpp"
#include <cstring>

//=========================================================================
//  TEXTURE STATISTICS
//=========================================================================

static s32 s_nTexture   = 0;
static s32 s_TextureMem = 0;

//=========================================================================

void texture::GetStats( s32* pNumTextureLoaded, s32* pTextureMemorySize )
{
    *pNumTextureLoaded  = s_nTexture;
    *pTextureMemorySize = s_TextureMem;
}


#ifdef A51_LOCAL_COOP
//=========================================================================
//  CO-OP HD BODY COLOURS
//
//  "COOPCOL2_<name>" / "COOPCOL3_<name>" are virtual textures: the texture
//  <name> with its colours swapped to red (2) or green (3).  Done on the
//  DXT block endpoints, so no game texture is stored anywhere.
//=========================================================================

static void CoopCol_Swap565( u16& c, s32 Variant )
{
    s32 r = ( c >> 11 ) & 31, g = ( c >> 5 ) & 63, b = c & 31;
    const s32 g5 = g >> 1;
    s32 nr, ng5, nb;
    if( Variant == 2 ) { nr = r;  ng5 = b;  nb = b; }      // yellow -> red
    else               { nr = b;  ng5 = g5; nb = b; }      // yellow -> green
    c = (u16)( ( nr << 11 ) | ( ( ng5 << 1 | ( ng5 >> 4 ) ) << 5 ) | nb );
}

static void CoopCol_Recolour( xbitmap& Bitmap, s32 Variant )
{
    const xbitmap::format F = Bitmap.GetFormat();
    s32 BlockSize, ColOff;
    if( F == xbitmap::FMT_DXT1 )                              { BlockSize = 8;  ColOff = 0; }
    else if( F == xbitmap::FMT_DXT3 || F == xbitmap::FMT_DXT5 ) { BlockSize = 16; ColOff = 8; }
    else { x_DebugMsg( "COOP-HD: texture format %d not recoloured\n", (int)F ); return; }

    byte* pData = const_cast<byte*>( Bitmap.GetPixelData( 0 ) );
    const s32 nBlocks = Bitmap.GetDataSize() / BlockSize;
    for( s32 i = 0; i < nBlocks; i++ )
    {
        byte* pB = pData + i * BlockSize + ColOff;
        u16 c0, c1;
        std::memcpy( &c0, pB, 2 );
        std::memcpy( &c1, pB + 2, 2 );
        const xbool FourColour = ( c0 > c1 );
        CoopCol_Swap565( c0, Variant );
        CoopCol_Swap565( c1, Variant );
        if( F == xbitmap::FMT_DXT1 && FourColour && ( c0 <= c1 ) )
        {
            // keep the 4-colour mode: swap the endpoints and the indices
            const u16 t = c0; c0 = c1; c1 = t;
            u32 idx; std::memcpy( &idx, pB + 4, 4 ); idx ^= 0x55555555u; std::memcpy( pB + 4, &idx, 4 );
        }
        std::memcpy( pB, &c0, 2 );
        std::memcpy( pB + 2, &c1, 2 );
    }
}
#endif

//=========================================================================
//  TEXTURE RESOURCE LOADER
//=========================================================================

static
struct texture_loader : public rsc_loader
{
    texture_loader( void ) : rsc_loader( "TEXTURE", ".xbmp" )
    {
    }

    //-------------------------------------------------------------------------

    virtual void* PreLoad( X_FILE*& pFile, const char* pFileName ) override
    {
        MEMORY_OWNER( "TEXTURE DATA" );
        texture* pTexture = new texture;
        ASSERT( pTexture );

#ifdef A51_LOCAL_COOP
        // virtual recoloured texture for the co-op HD body (see above)
        char const* pCol = std::strstr( pFileName, "COOPCOL" );
        if( pCol && ( pCol[7] == '2' || pCol[7] == '3' ) && pCol[8] == '_' )
        {
            char Orig[512];
            std::memcpy( Orig, pFileName, pCol - pFileName );
            x_strcpy( Orig + ( pCol - pFileName ), pCol + 9 );
            pFile = texture_file::LoadWithFallback( pTexture->m_bitmap, Orig );
            if( pFile ) CoopCol_Recolour( pTexture->m_bitmap, pCol[7] - '0' );
        }
        else
#endif
        pFile = texture_file::LoadWithFallback( pTexture->m_bitmap, pFileName );
        if( !pFile )
        {
            delete pTexture;
            return NULL;
        }

        return PreloadComplete( pTexture );
    }

    //-------------------------------------------------------------------------

    virtual void* PreLoad( X_FILE* pFp ) override
    {
        MEMORY_OWNER( "TEXTURE DATA" );
        texture* pTexture = new texture;
        ASSERT( pTexture );

        if( !texture_file::LoadXBMP( pTexture->m_bitmap, pFp ) )
        {
            delete pTexture;
            return NULL;
        }

        return PreloadComplete( pTexture );
    }

    //-------------------------------------------------------------------------

    virtual void* Resolve( void* pData )
    {
        texture* pTexture = static_cast<texture*>( pData );

        if( !vram_CreateTexture( pTexture->m_texture, pTexture->m_bitmap, TRUE, "texture" ) )
        {
            Unload( pTexture );
            x_throw( "Failed to create GPU texture." );
            return NULL;
        }

        return ( pTexture );
    }

    //-------------------------------------------------------------------------

    virtual void Unload( void* pData )
    {
        texture* pTexture = static_cast<texture*>( pData );

        s_TextureMem -= pTexture->m_bitmap.GetDataSize();
        s_nTexture--;

        vram_DestroyTexture( pTexture->m_texture );

        delete pTexture;
    }

private:

    static texture* PreloadComplete( texture* pTexture )
    {
        s_TextureMem += pTexture->m_bitmap.GetDataSize();
        s_nTexture++;
        return pTexture;
    }

} s_Texture_Loader;

//=========================================================================
//  CUBEMAP RESOURCE LOADER
//=========================================================================

static
struct cubemap_loader : public rsc_loader
{
    cubemap_loader( void ) : rsc_loader( "CUBEMAP", ".envmap" )
    {
    }

    //-------------------------------------------------------------------------

    virtual void* PreLoad( X_FILE* pFp )
    {
        cubemap* pCubemap = new cubemap;
        ASSERT( pCubemap );

        for( s32 i = 0; i < 6; i++ )
        {
            pCubemap->m_bitmap[i].Load( pFp );
            s_TextureMem += pCubemap->m_bitmap[i].GetDataSize();
            s_nTexture++;
        }

        return ( pCubemap );
    }

    //-------------------------------------------------------------------------

    virtual void* Resolve( void* pData )
    {
        cubemap* pCubemap = static_cast<cubemap*>( pData );

        if( !vram_CreateTextureCube( pCubemap->m_texture, pCubemap->m_bitmap, 6, TRUE, "cubemap" ) )
        {
            x_throw( "Failed to create GPU cubemap." );
            return NULL;
        }

        return ( pCubemap );
    }

    //-------------------------------------------------------------------------

    virtual void Unload( void* pData )
    {
        cubemap* pCubemap = static_cast<cubemap*>( pData );

        for( s32 i = 0; i < 6; i++ )
        {
            s_TextureMem -= pCubemap->m_bitmap[i].GetDataSize();
            s_nTexture--;
        }

        vram_DestroyTexture( pCubemap->m_texture );

        delete pCubemap;
    }

} s_Cubemap_Loader;

//=========================================================================
//  TEXTURE
//=========================================================================

texture::texture( void )
{
    m_texture                 = vram_texture();
    m_pShaderResourceOverride = NULL;
}

//=========================================================================

vram_texture const& texture::GetTexture( void ) const
{
    return m_texture;
}

//=========================================================================

shader_resource const* texture::GetShaderResource( void ) const
{
    if( m_pShaderResourceOverride )
    {
        return m_pShaderResourceOverride;
    }

    return vram_GetShaderResource( m_texture );
}

//=========================================================================

shader_resource const* texture::GetShaderResourceOverride( void ) const
{
    return m_pShaderResourceOverride;
}

//=========================================================================

void texture::SetShaderResourceOverride( shader_resource const* pResource )
{
    m_pShaderResourceOverride = pResource;
}

//=========================================================================
//  CUBEMAP
//=========================================================================

cubemap::cubemap( void )
{
    m_texture = vram_texture();
}

//=========================================================================

vram_texture const& cubemap::GetTexture( void ) const
{
    return m_texture;
}

//=========================================================================

shader_resource const* cubemap::GetShaderResource( void ) const
{
    return vram_GetShaderResource( m_texture );
}
