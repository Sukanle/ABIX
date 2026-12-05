#include "test_common.hpp"

#if SKL_MICS_USE_STD_REFLECTION
struct MicsConformanceProbe {
    int value = 1;

    int add(int x) const noexcept { return value + x; }
};
STATIC_TYPE_TAG(MicsConformanceProbe, "test::MicsConformanceProbe");
SKL_RFD_AUTO(MicsConformanceProbe)

static_assert(SRefl::field_count<TestVec3>() == 3);
static_assert(SRefl::field_at<TestVec3, 0>().name == "x");
static_assert(SRefl::field_at<TestVec3, 1>().name == "y");
static_assert(SRefl::field_at<TestVec3, 2>().name == "z");
static_assert(SRefl::field_at<TestVec3, 0>().offset == offsetof(TestVec3, x));
static_assert(SRefl::field_at<TestVec3, 1>().offset == offsetof(TestVec3, y));
static_assert(SRefl::field_at<TestVec3, 2>().offset == offsetof(TestVec3, z));
#endif

TEST_CASE("14.mics_integration", "[refl][prompt5-9]") {
    log_info("Test 14: verify ABIX integrates the static/dynamic mics facilities of the mics library");

    SECTION("5.static_fp_table_validation") {

        using table_type = SRefl::type_list<
            skl::abix::bridge::FnEntryTag<skl::abix::dll::FnSigV<int(int, int)>, URefl::cstr32("add")>,
            skl::abix::bridge::FnEntryTag<skl::abix::dll::FnSigV<double(double, double)>, URefl::cstr32("multiply")>,
            skl::abix::bridge::FnEntryTag<skl::abix::dll::FnSigV<int()>, URefl::cstr32("calc_state_alive")>>;

        static_assert(skl::abix::bridge::HasUniqueSigs<table_type>::value, "Table entries must have unique signatures");

        static_assert(skl::abix::bridge::FindBySig<table_type, skl::abix::dll::FnSigV<int(int, int)>>::index == 0,
            "add should be at index 0");
        static_assert(
            skl::abix::bridge::FindBySig<table_type, skl::abix::dll::FnSigV<double(double, double)>>::index == 1,
            "multiply should be at index 1");
        static_assert(skl::abix::bridge::FindBySig<table_type, skl::abix::dll::FnSigV<int()>>::index == 2,
            "calc_state_alive should be at index 2");
        static_assert(skl::abix::bridge::FindBySig<table_type, skl::abix::dll::FnSigV<float(float)>>::index == -1,
            "Unknown signature should return -1");

        log_info(" [FP] compile-time function table validation passed: 3 unique signatures, index lookup correct");
    }

    SECTION("6.any_cross_dll_parameter") {
        skl::abix::dll::Object lib;
        REQUIRE(lib.load(dll_path("math_dll").c_str()));

        auto add = skl::abix::dll::Function<int(int, int)>(lib, "add");
        REQUIRE(add.valid());
        auto result = skl::abix::bridge::dll_func_call_any(add, 3, 7);
        auto val = skl::abix::bridge::any_cast_val<int>(result);
        REQUIRE(val == 10);

        log_info(" [Any] dll_func_call_any(3,7) -> Any -> any_cast_val<int> = %d", val);
    }

    SECTION("7.registry_runtime_lookup") {
        auto calc_state_id = DRefl::type_id_of<CalcState>();
        auto calc_config_id = DRefl::type_id_of<CalcConfig>();
        auto shared_counter_id = DRefl::type_id_of<SharedCounter>();

        REQUIRE(calc_state_id != calc_config_id);
        REQUIRE(calc_config_id != shared_counter_id);
        REQUIRE(calc_state_id != shared_counter_id);

        log_info(" [Registry] CalcState id=(%llu,%llu), CalcConfig id=(%llu,%llu), SharedCounter id=(%llu,%llu)",
            static_cast<unsigned long long>(calc_state_id.lo), static_cast<unsigned long long>(calc_state_id.hi),
            static_cast<unsigned long long>(calc_config_id.lo), static_cast<unsigned long long>(calc_config_id.hi),
            static_cast<unsigned long long>(shared_counter_id.lo),
            static_cast<unsigned long long>(shared_counter_id.hi));
    }

    SECTION("8.typeinfo_struct_field_access") {
        auto ti = skl::abix::bridge::make_pod_type_info<TestVec3>("TestVec3");
        REQUIRE(ti.name == std::string("TestVec3"));
        REQUIRE(ti.kind == DRefl::Kind::Struct);
        REQUIRE(ti.size == sizeof(TestVec3));

        log_info(" [TypeInfo] TestVec3: name=%s, size=%zu, kind=Struct", ti.name, ti.size);

        auto field_x = skl::abix::bridge::make_offset_field<TestVec3, float, offsetof(TestVec3, x)>("x");
        REQUIRE(field_x.info.name == std::string("x"));
        REQUIRE(field_x.info.offset == offsetof(TestVec3, x));

        TestVec3 v = {1.0F, 2.0F, 3.0F};
        auto *px = static_cast<float *>(field_x.getter(&v));
        REQUIRE(*px == 1.0F);
        float new_val = 10.0F;
        field_x.setter(&v, &new_val);
        REQUIRE(v.x == 10.0f);

        log_info(" [TypeInfo] TestVec3::x field accessor: name=%s, offset=%u, getter/setter validated",
            field_x.info.name, field_x.info.offset);
    }

    SECTION("9.static_mics_field_info") {
        using Vec3Info = SRefl::TypeInfo<TestVec3>;

        static_assert(Vec3Info::_name == URefl::string_view("TestVec3 [class]"), "Static mics class name mismatch");

        constexpr auto &x_field = Vec3Info::Registry::_x;
        constexpr auto &y_field = Vec3Info::Registry::_y;
        constexpr auto &z_field = Vec3Info::Registry::_z;

        static_assert(x_field.getName() == URefl::string_view("x"), "Field name should be 'x'");
        static_assert(y_field.getName() == URefl::string_view("y"), "Field name should be 'y'");
        static_assert(z_field.getName() == URefl::string_view("z"), "Field name should be 'z'");

        static_assert(
            std::is_same_v<remove_cvref_t<decltype(x_field)>::traits::type, float>, "x field type should be float");
        static_assert(
            std::is_same_v<remove_cvref_t<decltype(y_field)>::traits::type, float>, "y field type should be float");
        static_assert(
            std::is_same_v<remove_cvref_t<decltype(z_field)>::traits::type, float>, "z field type should be float");

        static_assert(x_field.is_member(), "x should be a member variable");
        static_assert(!x_field.is_function(), "x should not be a function");
        static_assert(x_field.is_variable(), "x should be a variable");

        log_info(" [StaticRefl] TestVec3: x(Float), y(Float), z(Float) - compile-time field info validated");
    }

    log_info("ABIX successfully integrated the FP/Any/Registry/TypeInfo/StaticRefl facilities of mics");
}

#if SKL_MICS_USE_STD_REFLECTION
TEST_CASE("MICS std backend matches the macro backend", "[refl][std-reflection]") {
    auto &registry = DRefl::Registry::instance();

    auto *vec3 = registry.find_by_name("TestVec3");
    REQUIRE(vec3 != nullptr);
    REQUIRE(vec3->fields.size() == 3);
    REQUIRE(vec3->find_field("x") != nullptr);
    REQUIRE(vec3->find_field("y") != nullptr);
    REQUIRE(vec3->find_field("z") != nullptr);
    REQUIRE(vec3->find_field("x")->info.offset == offsetof(TestVec3, x));
    REQUIRE(vec3->find_field("y")->info.offset == offsetof(TestVec3, y));
    REQUIRE(vec3->find_field("z")->info.offset == offsetof(TestVec3, z));
    REQUIRE(vec3->find_field("x")->info.size == sizeof(float));
    REQUIRE(vec3->find_field("x")->info.alignment == alignof(float));

    auto *probe = registry.find_by_name("MicsConformanceProbe");
    REQUIRE(probe != nullptr);
    auto *add = probe->find_method("add");
    REQUIRE(add != nullptr);
    REQUIRE(add->is_const);
    REQUIRE(add->is_noexcept);
    REQUIRE(!add->is_static);
    REQUIRE(add->qualified_hash
            == SRefl::fn_traits<decltype(&MicsConformanceProbe::add), MicsConformanceProbe>::qualified_hash);

    MicsConformanceProbe object;
    object.value = 10;
    int arg = 5;
    void *args[] = {&arg};
    int result = 0;
    add->invoker(&object, args, &result);
    REQUIRE(result == 15);
}
#endif

TEST_CASE("runtime TypeId uses the full 128-bit identity") {
    using namespace skl::mics::rt;
    static_assert(sizeof(TypeId) == 16, "runtime TypeId must remain Hash128");
    const auto state = DRefl::type_id_of<CalcState>();
    const auto config = DRefl::type_id_of<CalcConfig>();
    REQUIRE(state != INVALID_TYPE_ID);
    REQUIRE(config != INVALID_TYPE_ID);
    REQUIRE(state != config);
    REQUIRE(state.lo != 0);
    REQUIRE(state.hi != 0);
}

TEST_CASE("TypeInfo is a borrowed, trivially copyable descriptor") {
    using namespace skl::mics::rt;
    static_assert(std::is_trivially_copyable<TypeInfo>::value, "TypeInfo must be a plain descriptor");
    static_assert(std::is_trivially_copyable<EnumInfo>::value, "EnumInfo must be a plain descriptor");
    static_assert(std::is_trivially_copyable<FnInfo>::value, "FnInfo must be a plain descriptor");

    constexpr TypeInfo empty{};
    static_assert(empty.name == nullptr, "default name");
    static_assert(empty.fields.size() == 0, "default field table");

    constexpr TypeInfo custom{
        "Custom", TypeId{1, 2},
         Kind::Struct, 8, {},
         {},
         {},
         nullptr
    };
    static_assert(custom.type_id.lo == 1 && custom.type_id.hi == 2, "constexpr TypeInfo");
    static_assert(custom.size == 8, "constexpr size");
    REQUIRE(custom.find_field("missing") == nullptr);
}

TEST_CASE("as_span adapts contiguous ownership without naming the container") {
    using namespace skl::mics::rt;
    int c_array[3] = {1, 2, 3};
    auto c_view = URefl::as_span(c_array);
    REQUIRE(c_view.size() == 3);
    REQUIRE(c_view.data()[1] == 2);

    std::vector<BaseInfo> bases{
        {TypeId{1, 2}, "Base", 0}
    };
    auto base_view = URefl::as_span(bases);
    REQUIRE(base_view.size() == 1);
    REQUIRE(base_view[0].name == std::string("Base"));

    URefl::vector_builder<int> builder;
    builder.push_back(7);
    builder.push_back(8);
    auto owned = std::move(builder).build();
    auto mics_view = URefl::as_span(owned);
    REQUIRE(mics_view.size() == 2);
    REQUIRE(mics_view[0] == 7);
}

TEST_CASE("TypeStorage owns the arrays a TypeInfo borrows") {
    using namespace skl::mics::rt;

    std::vector<BaseInfo> bases{
        {TypeId{1, 2}, "Base", 0}
    };
    std::vector<FieldAccessor> fields(2);
    std::vector<FnInfo> methods(1);

    TypeStorage storage;
    auto base_view = storage.own(URefl::as_span(bases));
    auto field_view = storage.own(URefl::as_span(fields));
    auto method_view = storage.own(URefl::as_span(methods));
    REQUIRE(storage.valid());
    REQUIRE(base_view.size() == 1);
    REQUIRE(field_view.size() == 2);
    REQUIRE(method_view.size() == 1);

    storage.view() = TypeInfo{
        "Owned", TypeId{3, 4},
         Kind::Struct, 16, base_view, field_view, method_view, nullptr
    };
    storage.freeze();

    auto view = storage.view();
    REQUIRE(view.name == std::string("Owned"));
    REQUIRE(view.fields.size() == 2);
    REQUIRE(view.has_base(TypeId{1, 2}));
}

TEST_CASE("vector routes allocation through an injected policy") {
    using namespace skl::mics::util;

    struct CountingPolicy {
        int allocations = 0;
        int frees = 0;

        static void *allocate(size_t size, size_t align, void *context) noexcept {
            auto *state = static_cast<CountingPolicy *>(context);
            ++state->allocations;
            return default_alloc_policy().allocate(size, align, nullptr);
        }

        static void deallocate(void *ptr, void *context) noexcept {
            auto *state = static_cast<CountingPolicy *>(context);
            ++state->frees;
            default_alloc_policy().deallocate(ptr, nullptr);
        }
    };

    CountingPolicy state;
    const alloc_policy policy{&CountingPolicy::allocate, &CountingPolicy::deallocate, &state};

    {
        vector_builder<int> builder(policy);
        REQUIRE(builder.push_back(1));
        REQUIRE(builder.push_back(2));
        auto values = std::move(builder).build();
        REQUIRE(values.size() == 2);
        REQUIRE(state.allocations >= 1);
    }
    REQUIRE(state.frees == state.allocations);

    struct alignas(64) Cacheline {
        int value;
    };

    vector_builder<Cacheline> aligned_builder;
    aligned_builder.push_back(Cacheline{42});
    auto aligned = std::move(aligned_builder).build();
    REQUIRE(aligned.size() == 1);
    REQUIRE(reinterpret_cast<std::uintptr_t>(aligned.data()) % alignof(Cacheline) == 0);
}

TEST_CASE("Registry unregisters a borrowed runtime descriptor") {
    using namespace skl::mics::rt;
    auto &registry = Registry::instance();
    const TypeId id{0x1234, 0x5678};
    REQUIRE(registry.find_by_id(id) == nullptr);

    TypeInfo info{"Temporary", id, Kind::Struct, 0, {}, {}, {}, nullptr};
    registry.register_type(info);
    REQUIRE(registry.find_by_id(id) != nullptr);
    REQUIRE(registry.unregister(id));
    REQUIRE(registry.find_by_id(id) == nullptr);
    REQUIRE_FALSE(registry.unregister(id));
}
