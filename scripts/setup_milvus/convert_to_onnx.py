import torch
import timm
import torch.nn.functional as F
import sys


#Do pip install timm

dir = '' if len(sys.argv) < 2 else sys.argv[1] + '/'

# Create the model
model = timm.create_model("mobilenetv2_100", pretrained=True, num_classes=0, global_pool="avg")
model.eval()

# Wrap in a simple nn.Module that includes L2 normalization
class ONNXWrapper(torch.nn.Module):
    def __init__(self, base_model):
        super().__init__()
        self.base = base_model

    def forward(self, x):
        features = self.base(x)
        return F.normalize(features, p=2, dim=1)

wrapped_model = ONNXWrapper(model)

# Dummy input based on model’s expected input size (e.g., [1, 3, 224, 224])
dummy_input = torch.randn(1, 3, 224, 224)


onnx_model_path = f"{dir}mobilenet_v2_embeddings.onnx"

# Export to ONNX
torch.onnx.export(
    wrapped_model,
    dummy_input,
    onnx_model_path,
    export_params=True,
    opset_version=11,
    input_names=["input"],
    output_names=["output"],
    dynamic_axes={"input": {0: "batch_size"}, "output": {0: "batch_size"}},
)

print(f"ONNX model exported at: {onnx_model_path}")