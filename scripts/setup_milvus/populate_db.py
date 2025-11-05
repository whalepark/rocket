import torch
from PIL import Image
import timm
from sklearn.preprocessing import normalize
from timm.data import resolve_data_config
from timm.data.transforms_factory import create_transform
from pymilvus import MilvusClient, DataType
import os

# !pip install pymilvus --upgrade
# !pip install timm
# !pip install scikit-learn
class FeatureExtractor:
    def __init__(self, modelname):
        # Load the pre-trained model
        self.model = timm.create_model(
            modelname, pretrained=True, num_classes=0, global_pool="avg"
        )
        self.model.eval()

        # Get the input size required by the model
        self.input_size = self.model.default_cfg["input_size"]

        config = resolve_data_config({}, model=modelname)
        # Get the preprocessing function provided by TIMM for the model
        self.preprocess = create_transform(**config)

    def __call__(self, imagepath):
        # Preprocess the input image
        input_image = Image.open(imagepath).convert("RGB")  # Convert to RGB if needed
        input_image = self.preprocess(input_image)

        # Convert the image to a PyTorch tensor and add a batch dimension
        input_tensor = input_image.unsqueeze(0)

        # Perform inference
        with torch.no_grad():
            output = self.model(input_tensor)

        # Extract the feature vector
        feature_vector = output.squeeze().numpy()

        return normalize(feature_vector.reshape(1, -1), norm="l2").flatten()
    
extractor = FeatureExtractor("mobilenetv2_100")

# Set up a Milvus client
# client = MilvusClient(uri="MobileNetV2.db")
client = MilvusClient(uri="http://localhost:19530")
# Create a collection in quick setup mode
if client.has_collection(collection_name="MobileNetV2Database"):
    print("Dropped last table")
    client.drop_collection(collection_name="MobileNetV2Database")
else:
    print("Table MobileNetV2Database did not already exist, creating it.")




schema = MilvusClient.create_schema(
    auto_id=True,                      #  Auto-generated IDs
    enable_dynamic_field=False,
)

# Step 2: Define Fields
schema.add_field(field_name="id", datatype=DataType.INT64, is_primary=True)
schema.add_field(field_name="vector", datatype=DataType.FLOAT_VECTOR, dim=1280)

# Optional: Add metadata fields
schema.add_field(field_name="filename", datatype=DataType.VARCHAR, max_length=256)

# Step 3: Optional Index Setup
index_params = client.prepare_index_params()
index_params.add_index(
    field_name="vector",
    index_type="AUTOINDEX",
    metric_type="IP",
)

# Step 4: Create Collection
client.create_collection(
    collection_name="MobileNetV2Database",
    schema=schema,
    index_params=index_params
)

script_dir = os.path.dirname(os.path.abspath(__file__))
root = os.path.join(script_dir, "../../dataset")

insert = True
if insert is True:
    for dirpath, foldername, filenames in os.walk(root):
        for filename in filenames:
            if filename.endswith(".jpg"):
                OrigFilepath = dirpath + "/" + filename
                DockFilepath = "/home/misun/postpocket/resources/dataset/val2017/" + filename
                print("Pushed embedding of ", DockFilepath, " into DB")
                image_embedding = extractor(OrigFilepath)
                client.insert(
                    "MobileNetV2Database",
                    {"vector": image_embedding, "filename": DockFilepath},
                )

print("DB Populated!")





# Python (Collection creation)
# client.create_collection(
#     collection_name="MobileNetV2Database",
#     fields=[
#         {"name": "vector", "type": "FloatVector", "params": {"dim": 1280}},  #This comes from output embedding size for mobilenetv2
#         {"name": "filename", "type": "VarChar", "params": {"max_length": 256}}, # Or adjust max_length
#         {"name": "id", "type": "INT64", "is_primary": True, "auto_id": True}  #Explicit id field
#     ],
#     metric_type="IP" #Currently the C++ SDK doesnt support COSINE similarity metric, also IP needs normalizing the vector which we do in FeatureExtractor.
# )
