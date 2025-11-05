Using milvus with rocket requires us to do the following things

1) Installing the [milvus-sdk-cpp](https://github.com/milvus-io/milvus-sdk-cpp) and copying the built `libmilvus_sdk.so` file in `rocket/lib`. Hint: Build the repo with flags: `-DMILVUS_WITH_GRPC=package -DBUILD_SHARED_LIBS=ON` to make sure it builds a shared library and uses the pre-existing grpc rather than fetching it from source.

2) Installing milvus [server](https://github.com/milvus-io/milvus/releases?q=%222.3.11%22&expanded=true) (v2.3.11) from the downloads page (under assets).

3) Run the milvus server and populate it with vector embeddings of our images by running the `populate_db.py` file.


The first two steps can also alternatively be done using the dockerfiles : `Milvus.Dockerfile` (for 1) and `MilvusServer.Dockerfile` (for 2) in the current directory.

In case you choose to use the dockerfile, use this command to run the server so that it uses the same network as the host:

```
docker run --privileged  -v /dev:/dev --network=host -v /localscratch/milvusDBStuff:/var/lib/milvus -it "$image_name"
```

A C++ program that shows the entire pipeline of doing an image search (on a pre populated vector DB) is present [here](https://github.com/richidubey/milvus-sdk-cpp/blob/Add-MobileNetV2/examples/MobileNetV2/main.cpp)
