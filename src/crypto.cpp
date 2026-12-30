#include "internal.hpp"
#include <cstring>

namespace sv::detail {
static_assert(crypto_pwhash_SALTBYTES==16);
static_assert(crypto_aead_xchacha20poly1305_ietf_KEYBYTES==32 &&
              crypto_aead_xchacha20poly1305_ietf_NPUBBYTES==24 &&
              crypto_aead_xchacha20poly1305_ietf_ABYTES==16);
static_assert(crypto_secretstream_xchacha20poly1305_KEYBYTES==32 &&
              crypto_secretstream_xchacha20poly1305_HEADERBYTES==24 &&
              crypto_secretstream_xchacha20poly1305_ABYTES==overhead);

void envelope(Header& h, Key& key, std::string_view password, bool create, bool preserve) {
    auto p = h.data();
    prefix(p,vault_magic,create);
    if (create) {
        if (!preserve) randombytes_buf(p+6,id_bytes);
        put(p+22,argon2id13_id,4);
        put(p+26,ops,8);
        put(p+34,memory_bytes,8);
        randombytes_buf(p+42,16);
        randombytes_buf(p+58,24);
        if (!preserve) randombytes_buf(key.value.data(),32);
    }
    // 文件里的编号与库枚举不同。先核对白名单，避免按外部输入申请任意大小的内存。
    require(get(p+22,4)==argon2id13_id && get(p+26,8)==ops && get(p+34,8)==memory_bytes,
            Errc::unsupported,"不支持此密钥派生参数");
    Key kek;
    require(crypto_pwhash(kek.value.data(),32,password.data(),password.size(),p+42,
            ops,memory_bytes,crypto_pwhash_ALG_ARGON2ID13)==0,Errc::crypto,"派生密钥失败，请检查可用内存");
    unsigned long long n = 0;
    if (create) {
        require(crypto_aead_xchacha20poly1305_ietf_encrypt(p+meta_prefix,&n,key.value.data(),
            32,p,meta_prefix,nullptr,p+58,kek.value.data())==0 && n==48,Errc::crypto,"封装密钥失败");
    } else {
        require(crypto_aead_xchacha20poly1305_ietf_decrypt(key.value.data(),&n,nullptr,
            p+meta_prefix,48,p,meta_prefix,p+58,kek.value.data())==0 && n==32,
            Errc::auth_failed,"主密码错误或保险箱头已损坏");
    }
}

Stream::Stream(Handle& file, const Header& h, const Key& key, const std::string& id,
               bool writing, const Id& raw, bool folders) {
    // 附加认证数据绑定当前保险箱、文件 ID 和独立流头。
    memcpy(ad.data(),h.data()+6,id_bytes);
    auto p = ad.data()+id_bytes;
    if (writing) {
        prefix(p,folders?"SVO2":object_magic,true);
        memcpy(p+6,raw.data(),id_bytes);
        require(crypto_secretstream_xchacha20poly1305_init_push(&state.value,p+22,
            key.value.data())==0,Errc::crypto,"加密流初始化失败");
        file.write(p,object_prefix);
    } else {
        file.read(p,object_prefix);
        nested=memcmp(p,"SVO2",4)==0;
        prefix(p,nested?"SVO2":object_magic,false);
        require(hex(p+6)==id,Errc::damaged,"对象 ID 不匹配");
        require(crypto_secretstream_xchacha20poly1305_init_pull(&state.value,p+22,
            key.value.data())==0,Errc::damaged,"流头损坏");
    }
}
void Stream::frame(Handle& file, Byte* data, size_t n, bool writing) {
    const Byte expected = n ? crypto_secretstream_xchacha20poly1305_TAG_MESSAGE :
                              crypto_secretstream_xchacha20poly1305_TAG_FINAL;
    unsigned long long actual = 0;
    if (writing) {
        require(crypto_secretstream_xchacha20poly1305_push(&state.value,cipher.data(),&actual,
            data,n,ad.data(),ad.size(),expected)==0 && actual==n+overhead,Errc::crypto,"加密失败");
        file.write(cipher.data(),n+overhead);
    } else {
        file.read(cipher.data(),n+overhead);
        Byte tag = 0;
        require(crypto_secretstream_xchacha20poly1305_pull(&state.value,data,&actual,&tag,
            cipher.data(),n+overhead,ad.data(),ad.size())==0 && actual==n && tag==expected,
            Errc::damaged,"文件帧损坏或认证失败");
    }
}
void Stream::body(Handle& input, Handle& out, Size left, bool writing, const Vault::Progress& cb, bool verify, Stream* rewrite) {
    auto total=left;
    if (cb) cb(0,total);
    Secret<std::array<Byte,chunk>> block;
    auto p = block.value.data();
    while (left) {
        auto n = std::min<Size>(left,chunk);
        if (writing) {
            input.read(p,n);
            frame(out,p,n,true);
        } else {
            frame(input,p,n,false);
            if (rewrite) rewrite->frame(out,p,n,true);
            else if (!verify) out.write(p,n);
        }
        left -= n;
        if (cb) cb(total-left,total);
    }
    // 空文件和恰好整块的文件也必须有且仅有一个空终止帧。
    frame(writing ? out : input,p,0,writing);
    input.eof();
    if (rewrite) rewrite->frame(out,p,0,true);
}
}
