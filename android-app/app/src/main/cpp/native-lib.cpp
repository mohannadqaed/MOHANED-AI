#include <jni.h>
#include <algorithm>
#include <string>
#include <vector>
#include <mutex>
#include "llama.h"

static llama_model *model = nullptr;
static llama_context *ctx = nullptr;
static std::mutex guard;
static bool backend = false;
static constexpr int PROMPT_CHUNK_SIZE = 16;
static constexpr int MAX_OUTPUT_TOKENS = 128;

static void clear_model() {
    if (ctx) { llama_free(ctx); ctx = nullptr; }
    if (model) { llama_model_free(model); model = nullptr; }
}

static void progress(JNIEnv *env, jobject thiz, const char *message) {
    jclass cls = env->GetObjectClass(thiz);
    if (!cls) return;
    jmethodID method = env->GetMethodID(cls, "onNativeProgress", "(Ljava/lang/String;)V");
    if (method) {
        jstring value = env->NewStringUTF(message);
        env->CallVoidMethod(thiz, method, value);
        env->DeleteLocalRef(value);
    }
    env->DeleteLocalRef(cls);
    if (env->ExceptionCheck()) env->ExceptionClear();
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_mohaned_ai_MainActivity_nativeLoadModel(JNIEnv *env, jobject, jstring jp) {
    if (!jp) return env->NewStringUTF("مسار النموذج غير صالح.");
    const char *p = env->GetStringUTFChars(jp, nullptr);
    if (!p) return env->NewStringUTF("تعذر قراءة مسار النموذج.");

    std::lock_guard<std::mutex> lock(guard);
    if (!backend) { llama_backend_init(); backend = true; }
    clear_model();

    auto mp = llama_model_default_params();
    mp.n_gpu_layers = 0;
    model = llama_model_load_from_file(p, mp);
    env->ReleaseStringUTFChars(jp, p);
    if (!model) return env->NewStringUTF("تعذر تحميل النموذج. تحقق من ملف GGUF والذاكرة المتاحة.");

    auto cp = llama_context_default_params();
    cp.n_ctx = 2048;
    cp.n_batch = 32;
    cp.n_ubatch = 16;
    cp.n_threads = 4;
    cp.n_threads_batch = 4;
    ctx = llama_init_from_model(model, cp);
    if (!ctx) {
        clear_model();
        return env->NewStringUTF("تعذر إنشاء سياق التشغيل. أغلق التطبيقات الأخرى ثم أعد المحاولة.");
    }
    return env->NewStringUTF("تم تحميل النموذج بنجاح. MOHANED AI جاهز بالعربية.");
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_mohaned_ai_MainActivity_nativeGenerate(JNIEnv *env, jobject thiz, jstring jq) {
    if (!jq) return env->NewStringUTF("السؤال فارغ.");
    const char *p = env->GetStringUTFChars(jq, nullptr);
    if (!p) return env->NewStringUTF("تعذر قراءة السؤال.");
    std::string q(p);
    env->ReleaseStringUTFChars(jq, p);

    std::lock_guard<std::mutex> lock(guard);
    if (!model || !ctx) return env->NewStringUTF("حمّل نموذج GGUF أولاً.");

    progress(env, thiz, "جارٍ تجهيز السؤال...");
    const std::string prompt =
        "<|im_start|>system\n"
        "أنت MOHANED AI، مساعد ذكي. أجب باللغة العربية فقط، إلا إذا طلب المستخدم لغة أخرى. "
        "استخدم معلومات صحيحة وواضحة ومباشرة. إذا لم تعرف الإجابة فقل إنك لا تعرف. "
        "لا تكتب رموز المحادثة أو وسوم HTML في إجابتك. "
        "إذا طلب المستخدم كلمة أو جملة قصيرة فقط، فنفذ طلبه دون شرح إضافي."
        "<|im_end|>\n"
        "<|im_start|>user\n" + q + "<|im_end|>\n"
        "<|im_start|>assistant\n";

    const llama_vocab *v = llama_model_get_vocab(model);
    std::vector<llama_token> tokens(prompt.size() + 32);
    int n = llama_tokenize(v, prompt.c_str(), (int)prompt.size(),
                           tokens.data(), (int)tokens.size(), true, true);
    if (n < 0) {
        tokens.resize((size_t)-n);
        n = llama_tokenize(v, prompt.c_str(), (int)prompt.size(),
                           tokens.data(), (int)tokens.size(), true, true);
    }
    if (n <= 0) return env->NewStringUTF("تعذر تحويل السؤال إلى رموز.");
    tokens.resize((size_t)n);
    if (tokens.size() >= 2000)
        return env->NewStringUTF("السؤال طويل جداً. اختصره ثم أعد الإرسال.");

    progress(env, thiz, "بدأت قراءة السؤال...");
    llama_memory_clear(llama_get_memory(ctx), true);

    const size_t total = tokens.size();
    for (size_t offset = 0; offset < total; offset += PROMPT_CHUNK_SIZE) {
        const int count = (int)std::min((size_t)PROMPT_CHUNK_SIZE, total - offset);
        auto batch = llama_batch_get_one(tokens.data() + offset, count);
        const int rc = llama_decode(ctx, batch);
        if (rc != 0) {
            std::string error = "تعذر تجهيز السؤال. رمز الخطأ: " + std::to_string(rc);
            return env->NewStringUTF(error.c_str());
        }
        std::string msg = "قراءة السؤال: " +
            std::to_string(std::min(offset + (size_t)count, total)) +
            "/" + std::to_string(total);
        progress(env, thiz, msg.c_str());
    }

    progress(env, thiz, "اكتملت قراءة السؤال؛ جارٍ توليد الإجابة بالعربية...");
    auto *sampler = llama_sampler_chain_init(llama_sampler_chain_default_params());
    if (!sampler) return env->NewStringUTF("تعذر تشغيل مولّد الإجابة.");
    llama_sampler_chain_add(sampler, llama_sampler_init_top_k(40));
    llama_sampler_chain_add(sampler, llama_sampler_init_top_p(0.90f, 1));
    llama_sampler_chain_add(sampler, llama_sampler_init_temp(0.30f));
    llama_sampler_chain_add(sampler, llama_sampler_init_dist(LLAMA_DEFAULT_SEED));

    std::string out;
    int generation_error = 0;
    for (int i = 0; i < MAX_OUTPUT_TOKENS; ++i) {
        llama_token id = llama_sampler_sample(sampler, ctx, -1);
        if (llama_vocab_is_eog(v, id)) break;

        std::vector<char> piece(256);
        int len = llama_token_to_piece(v, id, piece.data(), (int)piece.size(), 0, false);
        if (len < 0) {
            piece.resize((size_t)-len);
            len = llama_token_to_piece(v, id, piece.data(), (int)piece.size(), 0, false);
        }
        if (len > 0) out.append(piece.data(), (size_t)len);

        auto next = llama_batch_get_one(&id, 1);
        const int rc = llama_decode(ctx, next);
        if (rc != 0) { generation_error = rc; break; }

        if ((i + 1) % 8 == 0) {
            std::string msg = "جارٍ توليد الإجابة: " + std::to_string(i + 1) + " رمزاً...";
            progress(env, thiz, msg.c_str());
        }
    }
    llama_sampler_free(sampler);

    if (out.empty()) {
        if (generation_error != 0) {
            std::string error = "توقف التوليد. رمز الخطأ: " + std::to_string(generation_error);
            return env->NewStringUTF(error.c_str());
        }
        return env->NewStringUTF("لم ينتج النموذج إجابة. أعد المحاولة بسؤال قصير.");
    }
    if (generation_error != 0) {
        out += "\n\n[توقف التوليد بسبب خطأ رقم ";
        out += std::to_string(generation_error);
        out += "]";
    }
    return env->NewStringUTF(out.c_str());
}
