#include "tools/protobuf/StructuredProto.h"

#include <cstdint>
#include <memory>

#include <google/protobuf/descriptor.pb.h>
#include <google/protobuf/dynamic_message.h>
#include <gtest/gtest.h>

namespace openzl::protobuf {
namespace {

TEST(StructuredProto, BorrowedStreamsAndSnapshotProduceSameFrame)
{
    google::protobuf::DescriptorPool pool;
    google::protobuf::FileDescriptorProto schema;
    schema.set_name("structured_test.proto");
    schema.set_syntax("proto2");
    auto* msg = schema.add_message_type();
    msg->set_name("Record");
    auto* value = msg->add_field();
    value->set_name("value");
    value->set_number(1);
    value->set_type(google::protobuf::FieldDescriptorProto::TYPE_INT32);
    value->set_label(google::protobuf::FieldDescriptorProto::LABEL_OPTIONAL);

    const auto* file = pool.BuildFile(schema);
    ASSERT_NE(file, nullptr);
    const auto* record = file->message_type(0);
    google::protobuf::DynamicMessageFactory factory;
    std::unique_ptr<google::protobuf::Message> expected(factory.GetPrototype(record)->New());
    std::unique_ptr<google::protobuf::Message> decoded(expected->New());
    expected->GetReflection()->SetInt32(expected.get(), record->field(0), 42);

    const uint32_t ids[] = {1};
    const uint32_t types[] = {google::protobuf::FieldDescriptor::CPPTYPE_INT32, 0};
    const uint32_t values[] = {42};
    // The existing field-path tag for field 1 at the root.
    constexpr int tag = 0x7b69b604;
    StructuredProtoBuffers streams;
    streams.fieldIds = {reinterpret_cast<const unsigned char*>(ids), sizeof(ids)};
    streams.fieldTypes = {reinterpret_cast<const unsigned char*>(types), sizeof(types)};
    streams.valueStreams.push_back(
            {tag, 1, {reinterpret_cast<const unsigned char*>(values), sizeof(values)}, {}});

    // Snapshot header, controls, field header, then the field value.
    std::string snapshot;
    for (uint32_t word : {4u, 8u, 0u, 1u, ids[0], types[0], types[1],
                          static_cast<uint32_t>(tag), 1u, 4u, 0u, values[0]}) {
        for (unsigned shift = 0; shift < 32; shift += 8) {
            snapshot.push_back(static_cast<char>((word >> shift) & 0xffu));
        }
    }

    StructuredProtoCompressor compressor(*record);
    const auto frame = compressor.compress(makeStructuredProtoInputs(streams));
    EXPECT_EQ(frame, compressor.compressSample(snapshot));
    EXPECT_EQ(expected->SerializeAsString(), decompressStructuredProto(frame, *decoded));
}

} // namespace
} // namespace openzl::protobuf
