#include <jni.h>
#include <string>
#include <vector>
#include <mutex>
#include "llama.h"

static llama_model *model = nullptr;
static llama_context *ctx = nullptr;
static std::mutex guard;
static bool backend = false;

static void clear_model() {
    if (ctx) { llama_free(ctx); ctx = nullptr; }
    if (model) { llama_model_free(model); model = nullptr; }
}

static void progress(JNIEnv *env, jobject thiz, const char *message) {
    jclass cls = env->GetObjectClass(thiz);
    if (!cls) return;
    jmethodID method = env->GetMethodID(cls, "onNativeProgress", "(Ljava/lang/String;)V");
    if (method) {
        jstring text = env->NewStringUTF(message);
        env->CallVoidMethod(thiz, method, text);
        env->DeleteLocalRef(text);
    }
    env->DeleteLocalRef(cls);
    if (env->ExceptionCheck()) env->ExceptionClear();
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_mohaned_ai_MainActivity_nativeLoadModel(JNIEnv *env, jobject, jstring jp) {
    const char *p = env->GetStringUTFChars(jp, nullptr);
    std::lock_guard<std::mutex> lock(guard);
    if (!backend) { llama_backend_init(); backend = true; }
    clear_model();

    auto mp = llama_model_default_params();
    mp.n_gpu_layers = 0;
    model = llama_model_load_from_file(p, mp);
    env->ReleaseStringUTFChars(jp, p);

    if (!model) return env->NewStringUTF("تعذر تحميل النموذج. تحقق من ملف GGUF والذاكرة المتاحة.");

    auto cp = llama_context_default_params();
    cp.n_ctx = 1024;
    cp.n_batch = 128;
    cp.n_threads = 4;
    cp.n_threads_batch = 4;
    ctx = llama_init_from_model(model, cp);
    if (!ctx) {
        clear_model();
        return env->NewStringUTF("تعذر إنشاء سياق التشغيل. جرّب نموذجاً أصغر.");
    }
    return env->NewStringUTF("تم تحميل النموذج. اختبار التوليد جاهز.");
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_mohaned_ai_MainActivity_nativeGenerate(JNIEnv *env, jobject thiz, jstring jq) {
    const char *p = env->GetStringUTFChars(jq, nullptr);
    std::string q(p);
    env->ReleaseStringUTFChars(jq, p);

    std::lock_guard<std::mutex> lock(guard);
    if (!model || !ctx) return env->NewStringUTF("حمّل نموذج GGUF أولاً.");

    progress(env, thiz, "يتم تجهيز السؤال...");
    std::string prompt =
        "<|im_start|>system\nأنت MOHANED AI، مساعد ذكي. أجب باللغة العربية بوضوح واختصار.<|im_end|>\n"
        "<|im_start|>user\n" + q + "<|im_end|>\n<|im_start|>assistant\n";

    const llama_vocab *v = llama_model_get_vocab(model);
    std::vector<llama_token> tokens(prompt.size() + 16);
    int n = llama_tokenize(v, prompt.c_str(), (int)prompt.size(),
                           tokens.data(), (int)tokens.size(), true, false);
    if (n < 0) {
        tokens.resize((size_t)-n);
        n = llama_tokenize(v, prompt.c_str(), (int)prompt.size(),
                           tokens.data(), (int)tokens.size(), true, false);
    }
    if (n <= 0) return env->NewStringUTF("تعذر تحويل السؤال إلى رموز.");
    tokens.resize((size_t)n);
    if (tokens.size() >= 1000) return env->NewStringUTF("السؤال طويل جداً للاختبار. أرسل سؤالاً أقصر.");

    progress(env, thiz, "بدأت المعالجة؛ تجهيز مدخلات النموذج...");
    llama_memory_clear(llama_get_memory(ctx), true);
    auto batch = llama_batch_get_one(tokens.data(), (int)tokens.size());
    if (llama_decode(ctx, batch) != 0)
        return env->NewStringUTF("فشل النموذج أثناء قراءة السؤال.");

    progress(env, thiz, "تمت قراءة السؤال؛ يجري توليد الإجابة...");
    auto *sampler = llama_sampler_chain_init(llama_sampler_chain_default_params());
    llama_sampler_chain_add(sampler, llama_sampler_init_temp(0.7f));
    llama_sampler_chain_add(sampler, llama_sampler_init_dist(LLAMA_DEFAULT_SEED));

    std::string out;
    for (int i = 0; i < 48; ++i) {
        llama_token id = llama_sampler_sample(sampler, ctx, -1);
        if (llama_vocab_is_eog(v, id)) break;
        char piece[256];
        int len = llama_token_to_piece(v, id, piece, sizeof(piece), 0, false);
        if (len > 0) out.append(piece, (size_t)len);
        auto next = llama_batch_get_one(&id, 1);
        if (llama_decode(ctx, next) != 0) break;
        if ((i + 1) % 8 == 0) {
            std::string msg = "تم توليد " + std::to_string(i + 1) + " رمزاً...";
            progress(env, thiz, msg.c_str());
        }
    }
    llama_sampler_free(sampler);
    if (out.empty()) out = "لم ينتج النموذج نصاً. أعد المحاولة بسؤال قصير.";
    return env->NewStringUTF(out.c_str());
}
