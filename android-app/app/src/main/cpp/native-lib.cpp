#include <jni.h>
#include <string>
#include <vector>
#include <mutex>
#include "llama.h"
static llama_model *model=nullptr;
static llama_context *ctx=nullptr;
static std::mutex guard;
static bool backend=false;
static void clear_model(){if(ctx){llama_free(ctx);ctx=nullptr;}if(model){llama_model_free(model);model=nullptr;}}
extern "C" JNIEXPORT jstring JNICALL Java_com_mohaned_ai_MainActivity_nativeLoadModel(JNIEnv* env,jobject,jstring jp){
 const char *p=env->GetStringUTFChars(jp,nullptr); std::lock_guard<std::mutex> lock(guard);
 if(!backend){llama_backend_init();backend=true;} clear_model();
 auto mp=llama_model_default_params(); mp.n_gpu_layers=0; model=llama_model_load_from_file(p,mp); env->ReleaseStringUTFChars(jp,p);
 if(!model)return env->NewStringUTF("تعذر تحميل النموذج. تحقق من ملف GGUF والذاكرة المتاحة.");
 auto cp=llama_context_default_params(); cp.n_ctx=2048; cp.n_batch=512; cp.n_threads=4; cp.n_threads_batch=4;
 ctx=llama_init_from_model(model,cp); if(!ctx){clear_model();return env->NewStringUTF("تعذر إنشاء سياق التشغيل. جرّب نموذجاً أصغر.");}
 return env->NewStringUTF("تم تحميل النموذج بنجاح. اكتب سؤالك الآن.");
}
extern "C" JNIEXPORT jstring JNICALL Java_com_mohaned_ai_MainActivity_nativeGenerate(JNIEnv* env,jobject,jstring jq){
 const char *p=env->GetStringUTFChars(jq,nullptr); std::string q(p); env->ReleaseStringUTFChars(jq,p);
 std::lock_guard<std::mutex> lock(guard); if(!model||!ctx)return env->NewStringUTF("حمّل نموذج GGUF أولاً.");
 std::string prompt="<|im_start|>system\nأنت MOHANED AI، مساعد ذكي. أجب باللغة العربية بوضوح ودقة.<|im_end|>\n<|im_start|>user\n"+q+"<|im_end|>\n<|im_start|>assistant\n";
 const llama_vocab *v=llama_model_get_vocab(model); std::vector<llama_token> t(prompt.size()+16);
 int n=llama_tokenize(v,prompt.c_str(),(int)prompt.size(),t.data(),(int)t.size(),true,false);
 if(n<0){t.resize((size_t)-n);n=llama_tokenize(v,prompt.c_str(),(int)prompt.size(),t.data(),(int)t.size(),true,false);}
 if(n<=0)return env->NewStringUTF("تعذر تجهيز السؤال."); t.resize((size_t)n);
 llama_memory_clear(llama_get_memory(ctx),true);
 auto batch=llama_batch_get_one(t.data(),(int)t.size());
 if(llama_decode(ctx,batch)!=0)return env->NewStringUTF("حدث خطأ أثناء معالجة السؤال.");
 auto *sampler=llama_sampler_chain_init(llama_sampler_chain_default_params());
 llama_sampler_chain_add(sampler,llama_sampler_init_temp(0.7f));
 llama_sampler_chain_add(sampler,llama_sampler_init_dist(LLAMA_DEFAULT_SEED));
 std::string out;
 for(int i=0;i<160;i++){llama_token id=llama_sampler_sample(sampler,ctx,-1);if(llama_vocab_is_eog(v,id))break;
 char piece[256];int len=llama_token_to_piece(v,id,piece,sizeof(piece),0,false);if(len>0)out.append(piece,(size_t)len);
 auto next=llama_batch_get_one(&id,1);if(llama_decode(ctx,next)!=0)break;}
 llama_sampler_free(sampler);if(out.empty())out="لم ينتج النموذج إجابة. قد لا يكون متوافقاً مع قالب Qwen2.5.";
 return env->NewStringUTF(out.c_str());
}
